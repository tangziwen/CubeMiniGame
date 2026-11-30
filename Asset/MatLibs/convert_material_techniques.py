#!/usr/bin/env python3
import argparse
import json
import shutil
import sys
from pathlib import Path


PIPELINE_FIELDS = (
    "shaders",
    "cullFace",
    "CullMode",
    "RasterFillMode",
    "DepthTestEnable",
    "DepthWriteEnable",
    "BlendEnable",
    "EnableInstanced",
    "SrcBlendFactor",
    "DstBlendFactor",
)


def ordered_material(data):
    result = {}
    if "name" in data:
        result["name"] = data["name"]
    if "RenderStage" in data:
        stage = data.pop("RenderStage")
        data["DrawPassType"] = {"TRANSPARENT": "Transparent", "AFTER_DEPTH_CLEAR": "AfterDepthClear"}.get(stage, stage)
    if "DrawPassType" in data:
        result["DrawPassType"] = data["DrawPassType"]
    result["techniques"] = data["techniques"]
    if "property" in data:
        result["property"] = data["property"]

    emitted = {"name", "DrawPassType", "techniques", "property"}
    for key, value in data.items():
        if key not in emitted:
            result[key] = value
    return result


def load_json(path):
    with path.open("r", encoding="utf-8") as fp:
        return json.load(fp)


def write_json(path, data):
    newline = "\n"
    try:
        if b"\r\n" in path.read_bytes():
            newline = "\r\n"
    except FileNotFoundError:
        pass
    text = json.dumps(data, ensure_ascii=False, indent=4)
    path.write_text(text + "\n", encoding="utf-8", newline=newline)


def convert_file(path, dry_run, backup):
    data = load_json(path)

    if "techniques" in data:
        return "skip-techniques"

    if "shaders" not in data:
        return "skip-no-shaders"

    technique = {}
    for field in PIPELINE_FIELDS:
        if field in data:
            technique[field] = data.pop(field)

    data["techniques"] = {"default": technique}
    converted = ordered_material(data)

    if dry_run:
        return "would-convert"

    if backup:
        shutil.copy2(path, path.with_suffix(path.suffix + ".bak"))
    write_json(path, converted)
    return "converted"


def check_file(path):
    data = load_json(path)
    if "shaders" in data:
        return "legacy-shaders"
    if isinstance(data.get("base"), str) and data["base"]:
        return "ok"
    techniques = data.get("techniques")
    if not isinstance(techniques, dict) or "default" not in techniques:
        return "missing-techniques-default"
    return "ok"


def main():
    parser = argparse.ArgumentParser(description="Convert MatLibs material definitions to techniques.default format.")
    parser.add_argument("--root", default=Path(__file__).resolve().parent, type=Path, help="Directory containing material definitions.")
    parser.add_argument("--no-backup", action="store_true", help="Do not create .bak files before writing.")
    parser.add_argument("--check", action="store_true", help="Only check that material definitions use techniques.default.")
    parser.add_argument("--dry-run", action="store_true", help="Print what would be converted without writing.")
    args = parser.parse_args()

    root = args.root.resolve()
    mat_files = sorted(root.glob("*.matdef"))
    if not mat_files:
        print(f"no .matdef files found under {root}")
        return 0

    failed = []
    counts = {}
    for path in mat_files:
        try:
            if args.check:
                status = check_file(path)
            else:
                status = convert_file(path, args.dry_run, not args.no_backup)
        except Exception as exc:
            status = f"error: {exc}"

        counts[status] = counts.get(status, 0) + 1
        rel_path = path.relative_to(root)
        print(f"{status}: {rel_path}")

        if args.check and status != "ok":
            failed.append((path, status))
        elif status.startswith("error:"):
            failed.append((path, status))

    summary = ", ".join(f"{key}={value}" for key, value in sorted(counts.items()))
    print(f"summary: {summary}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
