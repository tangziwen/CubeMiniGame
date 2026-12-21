import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import zipfile


PROJECT = Path(__file__).resolve().parent
CONFIG = "EngineConfig.json"


def read_config(config):
    settings = json.loads(config.read_text(encoding="utf-8-sig"))
    if not isinstance(settings, dict) or settings.get("Engine") != "CubeEngine":
        raise ValueError(f"Expected Engine = CubeEngine in {config}")
    for group in ("Window", "Rendering", "Asset", "Debug", "Localization"):
        if not isinstance(settings.get(group), dict):
            raise ValueError(f"Invalid {group} in {config}")
    return settings


def asset_files(config, settings=None):
    if settings is None:
        settings = read_config(config)
    paths = settings["Asset"].get("SearchPaths")
    if not isinstance(paths, list) or not paths:
        raise ValueError(f"Invalid Asset.SearchPaths in {config}")

    files = {}
    project = config.resolve().parent
    for index, entry in enumerate(paths):
        if not isinstance(entry, dict) or entry.get("Type") not in ("discrete", "package"):
            raise ValueError(f"Invalid Asset.SearchPaths[{index}].Type in {config}")
        value = entry.get("Path")
        if not isinstance(value, str) or not value.strip() or "\0" in value:
            raise ValueError(f"Invalid Asset.SearchPaths[{index}].Path in {config}")
        if entry["Type"] == "package":
            continue
        root = (project / value).resolve()
        # The root itself is a runtime lookup location only.
        if root == project:
            continue
        if not root.is_dir():
            raise FileNotFoundError(f"Missing asset directory in {config}: {root}")
        if root in project.parents:
            raise ValueError(f"Refusing to package a parent of the project: {root}")

        for folder, directories, names in os.walk(root, onerror=raise_walk_error):
            if Path(folder) == root:
                directories[:] = [d for d in directories if d not in {"Shaders", "VulkanShaders"}]
            directories[:] = [d for d in directories if d not in {"ArtDev", "__pycache__"} and not d.startswith(".")]
            for name in names:
                source = Path(folder) / name
                if name.startswith(".") or source.suffix.lower() in {".exe", ".zip", ".pkg", ".pyc", ".py", ".psd", ".xcf"}:
                    continue
                # Match Tfile's first-hit search order, including on Windows.
                files.setdefault(source.relative_to(root), source)
    if not files:
        raise ValueError(f"No loose assets to package from {config}")
    return files


def raise_walk_error(error):
    raise error


def prepare_assets(files, work, cook):
    texconv = shutil.which("texconv.exe") or PROJECT / "Asset/treeTest/texconv.exe"
    names = set()
    for relative, source in files.items():
        convert = cook and "UITexture" not in relative.parts and relative.suffix.lower() in {".png", ".jpg", ".tga"}
        if convert:
            relative = relative.with_suffix(".dds")
        if relative in names:
            raise ValueError(f"Multiple assets would produce {relative}")
        names.add(relative)
        if convert:
            if not Path(texconv).is_file():
                raise FileNotFoundError("Cooking requires texconv.exe on PATH or in Asset/treeTest")
            cooked = work / relative
            cooked.parent.mkdir(parents=True, exist_ok=True)
            subprocess.run([
                texconv, "-f", "DXT5", "-vflip", "-keepcoverage", "0.5",
                "-nologo", "-o", cooked.parent, source
            ], check=True)
            source = cooked
        yield relative, source


def write_assets(assets, target, package):
    if package:
        with zipfile.ZipFile(target / "asset.pkg", "w", compression=zipfile.ZIP_DEFLATED) as archive:
            for relative, source in assets:
                archive.write(source, relative.as_posix())
        return {"Path": "./asset.pkg", "Type": "package"}

    for relative, source in assets:
        destination = target / "Asset" / relative
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, destination)
    return {"Path": "./Asset/", "Type": "discrete"}


def copy_python_runtime(binaries):
    # Embed the standard library alongside the DLL. Never ship a developer's site-packages.
    home = Path(sys.base_prefix)
    python = f"python{sys.version_info.major}{sys.version_info.minor}"
    if not (binaries / f"{python}.dll").is_file() or not (home / "Lib/encodings").is_dir():
        raise RuntimeError("Run DoShipping.py with the Windows Python version used by CubeClient (3.14)")
    with zipfile.ZipFile(binaries / f"{python}.zip", "w") as archive:
        for module in home.joinpath("Lib").iterdir():
            if module.stem not in sys.stdlib_module_names or module.stem in {"tkinter", "idlelib", "ensurepip"}:
                continue
            for source in module.rglob("*.py") if module.is_dir() else [module]:
                if source.suffix == ".py":
                    archive.write(source, source.relative_to(home / "Lib").as_posix())
    (binaries / f"{python}._pth").write_text(f"{python}.zip\nDLLs\n", encoding="ascii")
    extensions = binaries / "DLLs"
    extensions.mkdir()
    for source in home.joinpath("DLLs").iterdir():
        if source.suffix == ".pyd" and source.stem in sys.stdlib_module_names and source.stem != "_tkinter":
            shutil.copy2(source, extensions)
        elif source.name in {"libcrypto-3.dll", "libssl-3.dll", "libffi-8.dll", "sqlite3.dll", "zlib1.dll"}:
            shutil.copy2(source, extensions)
    shutil.copy2(home / "LICENSE.txt", binaries / "Python-LICENSE.txt")


def copy_runtime(target, bin_dir):
    binaries = target / "Binaries"
    binaries.mkdir()
    dlls = (PROJECT / "cmake/RuntimeDlls.txt").read_text(encoding="utf-8").splitlines()
    for name in ["CubeClient.exe", *dlls]:
        shutil.copy2(bin_dir / name, binaries)
    copy_python_runtime(binaries)
    for name in ["LICENSE", "logo.png", "logo_small.png"]:
        shutil.copy2(PROJECT / name, target)
    shutil.copytree(PROJECT / "Data", target / "Data",
                    ignore=shutil.ignore_patterns(".*", "PlayerData", "__pycache__", "*.pyc"))
    for name in ["Save", "Vehicles"]:
        (target / "Data/PlayerData" / name).mkdir(parents=True, exist_ok=True)


def ship(bin_dir, cook, package):
    config = PROJECT / CONFIG
    settings = read_config(config)
    files = asset_files(config, settings)
    output = PROJECT / "Shipping"
    if output.exists():
        if output.resolve() != output or not (output / "Binaries/CubeClient.exe").is_file():
            raise ValueError(f"Refusing to replace an unrecognized directory: {output}")
        read_config(output / CONFIG)
        if any(p.is_file() for p in (output / "Data/PlayerData").rglob("*")):
            raise ValueError(f"Move saved player data out of {output} before rebuilding")

    # Build beside Shipping. Keep the previous build intact if cooking or copying fails.
    with tempfile.TemporaryDirectory(prefix="Shipping.tmp-", dir=PROJECT) as temp:
        work = Path(temp)
        target = work / "Shipping"
        target.mkdir()
        copy_runtime(target, bin_dir)
        assets = prepare_assets(files, work / "Cooked", cook)
        entry = write_assets(assets, target, package)
        settings["Asset"]["SearchPaths"] = [entry, {"Path": "./", "Type": "discrete"}]
        settings["Debug"]["ShaderDebugInfo"] = False
        settings["Debug"]["DisableShaderOptimization"] = False
        (target / CONFIG).write_text(json.dumps(settings, ensure_ascii=False, indent="\t") + "\n", encoding="utf-8")
        previous = work / "Previous"
        if output.exists():
            output.rename(previous)
        try:
            target.rename(output)
        except OSError:
            if previous.exists():
                previous.rename(output)
            raise
    print(f"Shipped {len(files)} assets to {output} (cook={cook}, package={package})")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="Assemble a standalone CubeClient under Shipping/")
    parser.add_argument("--bin-dir", type=Path, default=PROJECT / "build/windows-msvc/RelWithDebInfo",
                        help="directory containing the built client and DLLs")
    parser.add_argument("--cook", action=argparse.BooleanOptionalAction, default=True,
                        help="convert non-UI textures to DDS (default: enabled)")
    parser.add_argument("--package", action=argparse.BooleanOptionalAction, default=True,
                        help="write asset.pkg instead of loose Asset/ files (default: enabled)")
    args = parser.parse_args()
    ship(args.bin_dir, args.cook, args.package)
