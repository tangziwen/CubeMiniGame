#!/usr/bin/env python3
import argparse
from pathlib import Path


TARGET_EXTENSIONS = {".cpp", ".h", ".md"}
SKIP_DIRS = {
    ".agents",
    ".git",
    ".kilo",
    ".memo",
    ".vs",
    ".vscode",
    "build",
    "external",
}
UTF8_BOM = b"\xef\xbb\xbf"


def parse_args():
    script_dir = Path(__file__).resolve().parent
    default_root = script_dir.parent

    parser = argparse.ArgumentParser(
        description="Normalize mixed line endings and GBK encoding in project C++/Markdown files."
    )
    parser.add_argument(
        "--root",
        default=str(default_root),
        help="Repository root to scan. Defaults to the parent directory of this script.",
    )
    parser.add_argument(
        "--dry-run",
        action="store_true",
        help="Report changes without writing files.",
    )
    parser.add_argument(
        "--verbose",
        action="store_true",
        help="Print skipped and undecodable files.",
    )
    return parser.parse_args()


def should_skip_dir(path):
    return path.name.lower() in SKIP_DIRS


def iter_target_files(root):
    stack = [root]
    while stack:
        current = stack.pop()
        try:
            entries = list(current.iterdir())
        except OSError as exc:
            yield current, "read-error: {}".format(exc)
            continue

        for entry in reversed(entries):
            if entry.is_dir():
                if not should_skip_dir(entry):
                    stack.append(entry)
                continue

            if entry.is_file() and entry.suffix.lower() in TARGET_EXTENSIONS:
                yield entry, None


def detect_line_endings(data):
    crlf = data.count(b"\r\n")
    without_crlf = data.replace(b"\r\n", b"")
    lf = without_crlf.count(b"\n")
    cr = without_crlf.count(b"\r")
    styles = sum(1 for count in (crlf, lf, cr) if count > 0)
    return styles > 1


def normalize_line_endings(text):
    return text.replace("\r\n", "\n").replace("\r", "\n")


def decode_bytes(data):
    try:
        has_bom = data.startswith(UTF8_BOM)
        encoding = "utf-8-sig" if has_bom else "utf-8"
        return data.decode(encoding), has_bom, None
    except UnicodeDecodeError:
        pass

    try:
        return data.decode("gbk"), True, None
    except UnicodeDecodeError as exc:
        return None, False, "undecodable: {}".format(exc)


def analyze_file(path):
    try:
        data = path.read_bytes()
    except OSError as exc:
        return None, "read-error: {}".format(exc)

    if b"\0" in data:
        return None, "binary-like: contains NUL byte"

    text, encoding_changed, decode_error = decode_bytes(data)
    if decode_error:
        return None, decode_error

    line_endings_changed = detect_line_endings(data)
    if line_endings_changed:
        text = normalize_line_endings(text)

    if not line_endings_changed and not encoding_changed:
        return {"changed": False}, None

    new_data = text.encode("utf-8")
    reasons = []
    if line_endings_changed:
        reasons.append("line endings")
    if encoding_changed:
        reasons.append("encoding")

    return {
        "changed": True,
        "data": new_data,
        "reasons": reasons,
    }, None


def reason_label(reasons):
    return " + ".join(reasons)


def display_path(path, root):
    try:
        return str(path.relative_to(root))
    except ValueError:
        return str(path)


def main():
    args = parse_args()
    root = Path(args.root).resolve()

    if not root.exists() or not root.is_dir():
        raise SystemExit("Root does not exist or is not a directory: {}".format(root))

    changed_files = []
    skipped_files = []

    for path, iter_error in iter_target_files(root):
        if iter_error:
            skipped_files.append((path, iter_error))
            continue

        result, error = analyze_file(path)
        if error:
            skipped_files.append((path, error))
            continue

        if not result["changed"]:
            continue

        if not args.dry_run:
            try:
                path.write_bytes(result["data"])
            except OSError as exc:
                skipped_files.append((path, "write-error: {}".format(exc)))
                continue

        changed_files.append((path, result["reasons"]))

    if changed_files:
        prefix = "Would change" if args.dry_run else "Changed"
        print("{} files:".format(prefix))
        for path, reasons in changed_files:
            print("  {}: {}".format(display_path(path, root), reason_label(reasons)))
    else:
        print("No files changed.")

    if args.verbose and skipped_files:
        print("Skipped files:")
        for path, reason in skipped_files:
            print("  {}: {}".format(display_path(path, root), reason))


if __name__ == "__main__":
    main()
