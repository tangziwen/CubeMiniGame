#!/usr/bin/env python3
import argparse
import json
import shutil
import sys
from pathlib import Path


LEGACY_MAP_FIELDS = {
    "diffuseMap": "DiffuseMap",
    "normalMap": "NormalMap",
    "roughnessMap": "RoughnessMap",
    "metallicMap": "MetallicMap",
}

LEGACY_MATERIAL_FIELDS = {
    "diffuseMap",
    "specularMap",
    "ambientMap",
    "emissiveMap",
    "heightMap",
    "normalMap",
    "shininessMap",
    "opacityMap",
    "displacementMap",
    "lightMap",
    "reflectionMap",
}

TECHNIQUE_FIELDS = (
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


def read_text(path):
    raw = path.read_bytes()
    newline = "\r\n" if b"\r\n" in raw else "\n"
    for encoding in ("utf-8-sig", "utf-8", "gbk"):
        try:
            return raw.decode(encoding), newline
        except UnicodeDecodeError:
            continue
    return raw.decode("utf-8", errors="replace"), newline


def load_json(path):
    text, newline = read_text(path)
    return json.loads(text), newline


def write_json(path, data, newline):
    text = json.dumps(data, ensure_ascii=False, indent=4)
    path.write_text(text + "\n", encoding="utf-8", newline=newline)


def non_empty_string(value):
    return isinstance(value, str) and len(value) > 0


def convert_property_maps(material):
    maps = {}
    properties = material.get("property")
    if not isinstance(properties, dict):
        return maps
    for item in properties.get("maps", []):
        if not isinstance(item, list) or len(item) < 1:
            continue
        if len(item) > 2 and non_empty_string(item[2]):
            maps[item[0]] = item[2]
    return maps


def convert_property_attributes(material):
    properties = material.get("property")
    if not isinstance(properties, dict):
        return []
    attributes = properties.get("attributes", [])
    return attributes if isinstance(attributes, list) else []


def convert_legacy_maps(material):
    maps = {}
    for old_name, new_name in LEGACY_MAP_FIELDS.items():
        value = material.get(old_name)
        if non_empty_string(value):
            maps[new_name] = value
    return maps


def convert_technique_overrides(material):
    overrides = {}
    for field in TECHNIQUE_FIELDS:
        if field in material:
            overrides[field] = material[field]
    return overrides


def remove_empty_techniques(material):
    techniques = material.get("techniques")
    if not isinstance(techniques, dict):
        return False

    for technique in techniques.values():
        if not isinstance(technique, dict) or len(technique) > 0:
            return False

    del material["techniques"]
    return True


def convert_material_entry(material):
    if not isinstance(material, dict):
        return material, False

    if "base" in material:
        return material, remove_empty_techniques(material)
    if "Material" in material and not any(field in material for field in LEGACY_MATERIAL_FIELDS) and "shaders" not in material:
        converted = dict(material)
        converted["base"] = f"MatLibs/{converted.pop('Material')}.matdef"
        if "RenderStage" in converted:
            converted["DrawPassType"] = converted.pop("RenderStage")
        remove_empty_techniques(converted)
        return converted, True

    is_legacy_model_entry = any(field in material for field in LEGACY_MATERIAL_FIELDS)
    is_legacy_material_json = "shaders" in material or "property" in material
    if not is_legacy_model_entry and not is_legacy_material_json:
        return material, False

    result = {}
    result["base"] = f"MatLibs/{material.get('effectType', 'ModelPBR')}.matdef"

    if "RenderStage" in material:
        stage = material["RenderStage"]
        result["DrawPassType"] = {"TRANSPARENT": "Transparent", "AFTER_DEPTH_CLEAR": "AfterDepthClear"}.get(stage, stage)

    technique_overrides = convert_technique_overrides(material)
    if technique_overrides:
        result["techniques"] = {"default": technique_overrides}

    maps = convert_legacy_maps(material)
    maps.update(convert_property_maps(material))
    if maps:
        result["maps"] = maps

    attributes = convert_property_attributes(material)
    if attributes:
        result["attributes"] = attributes

    return result, True


def material_list_status(material):
    if not isinstance(material, dict):
        return "invalid-material"
    if "shaders" in material:
        return "legacy-shaders"
    for field in LEGACY_MATERIAL_FIELDS:
        if field in material:
            return f"legacy-{field}"
    for field in TECHNIQUE_FIELDS:
        if field in material:
            return f"top-level-{field}"
    if "base" not in material:
        return "missing-material"
    return "ok"


def convert_material_list_file(path, dry_run, backup):
    data, newline = load_json(path)
    material_list = data.get("MaterialList")
    if not isinstance(material_list, list):
        return "skip-no-MaterialList"

    changed = False
    converted = []
    for material in material_list:
        new_material, did_convert = convert_material_entry(material)
        changed = changed or did_convert
        converted.append(new_material)

    if not changed:
        return "skip-current"

    data["MaterialList"] = converted
    if dry_run:
        return "would-convert"

    if backup:
        shutil.copy2(path, path.with_suffix(path.suffix + ".bak"))
    write_json(path, data, newline)
    return "converted"


def convert_tzw_file(path, dry_run, backup):
    data, newline = load_json(path)
    embedded = data.pop("materialList", None)
    sidecar = find_material_list_for_tzw(path, data)
    if embedded is None:
        if sidecar and sidecar.is_file():
            return "skip-current"
        raise ValueError("missing material slot table")

    if sidecar:
        slots = load_json(sidecar)[0]["MaterialList"]
    else:
        slots = [convert_material_entry(material)[0] for material in embedded]
        sidecar = path.with_suffix(".matList")
        if sidecar.exists() and load_json(sidecar)[0].get("MaterialList") != slots:
            raise ValueError(f"conflicting material slot table: {sidecar}")
        data["MaterialsFileName"] = sidecar.name

    if dry_run:
        return "would-convert"
    if backup:
        shutil.copy2(path, path.with_suffix(path.suffix + ".bak"))
    if not sidecar.exists():
        write_json(sidecar, {"MaterialList": slots}, "\n")
    if "info" in data:
        data["info"]["materialAmount"] = len(slots)
    write_json(path, data, newline)
    return "converted"


def find_material_list_for_tzw(path, data):
    material_file = data.get("MaterialsFileName")
    if not isinstance(material_file, str) or len(material_file) == 0:
        return None
    return path.parent / material_file


def gather_targets(root):
    return sorted(root.rglob("*.tzw")), sorted(root.rglob("*.matList"))


def check_tzw_file(path):
    data, _ = load_json(path)
    if "materialList" in data:
        return "embedded-materialList"
    sidecar = find_material_list_for_tzw(path, data)
    if not sidecar or not sidecar.is_file():
        return "missing-material-slot-table"
    slots = load_json(sidecar)[0]["MaterialList"]
    for mesh in data["MeshList"]:
        index = mesh.get("materialIndex")
        if type(index) is not int or not 0 <= index < len(slots):
            return "invalid-material-index"
    return "ok"


def check_material_list_file(path):
    data, _ = load_json(path)
    material_list = data.get("MaterialList")
    if not isinstance(material_list, list):
        return "missing-MaterialList"
    for material in material_list:
        status = material_list_status(material)
        if status != "ok":
            return status
    return "ok"


def print_result(root, status, path):
    try:
        rel_path = path.relative_to(root)
    except ValueError:
        rel_path = path
    print(f"{status}: {rel_path}")


def main():
    parser = argparse.ArgumentParser(description="Move model material slots into .matList files referencing .matdef assets.")
    parser.add_argument("--root", default=Path(__file__).resolve().parent, type=Path, help="Asset root to scan.")
    parser.add_argument("--write", action="store_true", help="Write converted files. Without this, the script only reports.")
    parser.add_argument("--dry-run", action="store_true", help="Report what would be converted without writing.")
    parser.add_argument("--check", action="store_true", help="Validate that referenced model material lists are in the new format.")
    parser.add_argument("--backup", action="store_true", help="Create .bak files before writing.")
    args = parser.parse_args()

    root = args.root.resolve()
    dry_run = args.dry_run or not args.write
    tzw_files, mat_list_files = gather_targets(root)

    failed = []
    counts = {}

    for path in tzw_files:
        try:
            status = check_tzw_file(path) if args.check else convert_tzw_file(path, dry_run, args.backup)
        except Exception as exc:
            status = f"error: {exc}"
        counts[status] = counts.get(status, 0) + 1
        print_result(root, status, path)
        if args.check and status != "ok":
            failed.append((path, status))
        elif status.startswith("error:"):
            failed.append((path, status))

    for path in mat_list_files:
        try:
            status = check_material_list_file(path) if args.check else convert_material_list_file(path, dry_run, args.backup)
        except Exception as exc:
            status = f"error: {exc}"
        counts[status] = counts.get(status, 0) + 1
        print_result(root, status, path)
        if args.check and status != "ok":
            failed.append((path, status))
        elif status.startswith("error:"):
            failed.append((path, status))

    summary = ", ".join(f"{key}={value}" for key, value in sorted(counts.items()))
    print(f"summary: {summary}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
