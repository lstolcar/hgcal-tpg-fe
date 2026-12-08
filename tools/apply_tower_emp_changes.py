#!/usr/bin/env python3
"""Install early-trimming TB+4 / sixteenths changes with backups and preserved local Makefile settings."""
import argparse
import json
from pathlib import Path
import re
import shutil
import tempfile

FILES = [
    "Makefile.towers",
    "TPGStage1Emulation/TowerSums.cpp",
    "TPGStage1Emulation/TowerSums.h",
    "TPGStage1Emulation/Utilities.h",
    "TPGStage1Emulation/TowerSumsFirmware.cpp",
    "TPGStage1Emulation/TowerSumsFirmware.h",
    "TPGStage1Emulation/TowerEmpReader.cpp",
    "TPGStage1Emulation/TowerEmpReader.h",
    "stage1-PRR/EmulTowerPRRTest.cpp",
    "stage1-PRR/TOWER_EMP.md",
    "tests/test_tower_arithmetic.cpp",
    "tests/test_tower_firmware.cpp",
    "tests/test_tower_emp.cpp",
    "tests/test_tower_cli.sh",
    "tests/data/tower_emp/CE_E_test.vh",
    "tests/data/tower_emp/CE_H_test.vh",
    "tests/data/tower_emp/low_energy_emp.txt",
    "tests/data/tower_emp/saturation_emp.txt",
    "tests/data/tower_emp/bounded_saturation_emp.txt",
    "tests/data/tower_emp/zero_emp.txt",
    "tools/apply_tower_emp_changes.py",
]
IGNORE_LINES = [
    "!/tests/data/", "!/tests/data/tower_emp/",
    "!/tests/data/tower_emp/*.txt", "!/tests/data/tower_emp/*.vh",
]


def patched_makefile(content):
    pattern = r"(?m)^EmulTowerPRRTest\.exe:[^\n]*(?:\n\t[^\n]*)*(?:\n)?"
    matches = list(re.finditer(pattern, content))
    if len(matches) != 1:
        raise ValueError("Expected exactly one EmulTowerPRRTest.exe target in Makefile")
    replacement = "EmulTowerPRRTest.exe:\n\t$(MAKE) -f Makefile.towers EmulTowerPRRTest.exe\n"
    if ".PHONY: EmulTowerPRRTest.exe" not in content:
        replacement = ".PHONY: EmulTowerPRRTest.exe\n" + replacement
    match = matches[0]
    return content[:match.start()] + replacement + content[match.end():]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("repository", type=Path)
    parser.add_argument("--dry-run", action="store_true")
    args = parser.parse_args()
    repository = args.repository.expanduser().resolve()
    package = Path(__file__).resolve().parent
    if not (package / "TPGStage1Emulation").is_dir():
        package = package.parent
    if package == repository:
        parser.error("Unpack the installation package separately from the target repository")
    for relative in ("TPGStage1Emulation/Utilities.cpp", "TPGStage1Emulation/TowerSums.cpp", "Makefile", ".gitignore"):
        if not (repository / relative).is_file():
            parser.error("Missing repository file: " + relative)
    for relative in FILES:
        if not (package / relative).is_file():
            parser.error("Incomplete package: " + relative)
    for relative in FILES + ["Makefile", ".gitignore"]:
        destination = repository / relative
        if destination.is_symlink():
            parser.error("Refusing to replace a symbolic link: " + relative)
        for parent in destination.parents:
            if parent == repository:
                break
            if parent.is_symlink():
                parser.error("Target directory is a symbolic link: " + str(parent))
    try:
        makefile = patched_makefile((repository / "Makefile").read_text())
    except ValueError as error:
        parser.error(str(error))
    ignore = (repository / ".gitignore").read_text()
    missing = [line for line in IGNORE_LINES if line not in ignore.splitlines()]
    if missing:
        ignore = ignore.rstrip("\n") + "\n\n# Small C++ EMP test fixtures.\n" + "\n".join(missing) + "\n"
    if args.dry_run:
        print("Would install:")
        print("\n".join(FILES))
        print("Would update only the EMP target in Makefile and append narrow .gitignore exceptions.")
        return
    backup = Path(tempfile.mkdtemp(prefix="hgcal_tower_early_backup_", dir=str(Path.home())))
    replaced = []
    for relative in FILES + ["Makefile", ".gitignore"]:
        original = repository / relative
        if original.exists():
            saved = backup / relative
            saved.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(original, saved)
            replaced.append(relative)
    (backup / "manifest.json").write_text(json.dumps({
        "repository": str(repository), "replaced": replaced, "installed": FILES,
        "patched": ["Makefile", ".gitignore"],
    }, indent=2) + "\n")
    for relative in FILES:
        destination = repository / relative
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(package / relative, destination)
    (repository / "Makefile").write_text(makefile)
    (repository / ".gitignore").write_text(ignore)
    print("Original files saved to:", backup)
    print("Installed files:", len(FILES))
    print("Installed early trimming TB+4, X=T>>4 and shift-based fractions; local Makefile settings were preserved.")


if __name__ == "__main__":
    main()
