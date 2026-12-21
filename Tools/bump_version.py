#!/usr/bin/env python3
"""Sets every version in the repository to the current UTC time.

The version is YY.M.D.HHMM, as in 26.12.20.1333 for 2026-12-20 13:33 UTC.
After replacing, every tracked text file is scanned for anything still shaped
like a version, and the script fails if one differs from the new version.

    python Tools/bump_version.py            # write the files
    python Tools/bump_version.py --dry-run  # only show what would change
"""

import argparse
import datetime
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# A version with '.' or ',' between its four parts, and no spaces.
VERSION = r"\d{2}([.,])\d{1,2}\1\d{1,2}\1\d{1,4}"
VERSION_SHAPE = re.compile(r"(?<![\w.,])" + VERSION + r"(?![\w.,])")

# (file, pattern with the version as group "v", expected number of matches)
TARGETS = [
    ("Source/version.h", r"#define PRODUCT_VERSION (?P<v>\S+)", 1),
    ("Source/version.h", r'#define SPRODUCT_VERSION "(?P<v>[^"]+)"', 1),
    ("Source/res/resource.rc", r"FILEVERSION\s+(?P<v>\S+)", 1),
    ("Source/res/resource.rc", r"PRODUCTVERSION\s+(?P<v>\S+)", 1),
    ("Source/res/resource.rc", r'VALUE "FileVersion", "(?P<v>[^"]+)"', 1),
    ("Source/res/resource.rc", r'VALUE "ProductVersion", "(?P<v>[^"]+)"', 1),
    ("InnoSetup/trgkASIO.iss", r'#define MyAppVersion "(?P<v>[^"]+)"', 1),
]

# resource.rc isn't UTF-8.
ENCODINGS = {"Source/res/resource.rc": "latin-1"}


def utc_version():
    now = datetime.datetime.now(datetime.timezone.utc)
    return (now.year % 100, now.month, now.day, now.hour * 100 + now.minute)


def read(rel):
    # newline="" keeps CRLF as it is.
    with open(ROOT / rel, encoding=ENCODINGS.get(rel, "utf-8"), newline="") as f:
        return f.read()


def write(rel, text):
    with open(ROOT / rel, "w", encoding=ENCODINGS.get(rel, "utf-8"), newline="") as f:
        f.write(text)


def replace_targets(parts, dry_run):
    files = {}
    for rel, pattern, expected in TARGETS:
        text = files.get(rel) or read(rel)
        matches = list(re.finditer(pattern, text))
        if len(matches) != expected:
            sys.exit(f"{rel}: expected {expected} match(es) of {pattern!r}, found {len(matches)}")
        for m in reversed(matches):
            old = m.group("v")
            sep = "," if "," in old else "."
            new = sep.join(str(p) for p in parts)
            if not re.fullmatch(VERSION, old):
                sys.exit(f"{rel}: {old!r} doesn't look like a version")
            print(f"{rel}: {old} -> {new}")
            text = text[:m.start("v")] + new + text[m.end("v"):]
        files[rel] = text
    if not dry_run:
        for rel, text in files.items():
            write(rel, text)
    return files


def tracked_text_files():
    out = subprocess.run(["git", "ls-files", "-z"], cwd=ROOT, capture_output=True, check=True).stdout
    for rel in out.decode("utf-8").split("\0"):
        if not rel:
            continue
        data = (ROOT / rel).read_bytes() if (ROOT / rel).is_file() else b""
        if b"\0" in data[:8192]:
            continue  # binary
        yield rel, data.decode(ENCODINGS.get(rel, "utf-8"), errors="replace")


def check_leftovers(parts, replaced):
    wanted = {".".join(map(str, parts)), ",".join(map(str, parts))}
    leftovers = []
    for rel, text in tracked_text_files():
        text = replaced.get(rel, text)
        for m in VERSION_SHAPE.finditer(text):
            if m.group(0) not in wanted:
                line = text.count("\n", 0, m.start()) + 1
                leftovers.append(f"{rel}:{line}: {m.group(0)}")
    if leftovers:
        print("Version-like strings not updated (add them to TARGETS):", file=sys.stderr)
        for leftover in leftovers:
            print("  " + leftover, file=sys.stderr)
        sys.exit(1)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--dry-run", action="store_true", help="show the changes without writing them")
    args = parser.parse_args()

    parts = utc_version()
    replaced = replace_targets(parts, args.dry_run)
    check_leftovers(parts, replaced)
    print("Version", ".".join(map(str, parts)), "(dry run)" if args.dry_run else "")


if __name__ == "__main__":
    main()
