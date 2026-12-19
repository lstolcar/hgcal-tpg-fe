#!/usr/bin/env python3
"""Install the single TowerSums.cpp implementation and E/H drivers, preserving local Makefile settings."""
import argparse
import json
from pathlib import Path
import re
import shutil
import tempfile

FILES = [
    "README.md",
    "Makefile.towers",
    "TPGStage1Emulation/TowerSums.cpp",
    "TPGStage1Emulation/TowerSums.h",
    "TPGStage1Emulation/Utilities.h",
    "TPGStage1Emulation/TowerEmpReader.cpp",
    "TPGStage1Emulation/TowerEmpReader.h",
    "TPGStage1Emulation/TowerVFin.cpp",
    "TPGStage1Emulation/TowerVFin.h",
    "stage1-PRR/EmulTowerPRRTest.cpp",
    "stage1-PRR/EmulTowerVFinTest.cpp",
    "stage1-PRR/TOWER_EMP.md",
    "stage1-PRR/TOWER_VFIN.md",
    "tests/test_tower_arithmetic.cpp",
    "tests/test_tower_emp.cpp",
    "tests/test_tower_cli.sh",
    "tests/test_tower_vfin.cpp",
    "tests/test_tower_vfin_cli.sh",
    "tests/data/tower_emp/CE_E_test.vh",
    "tests/data/tower_emp/CE_H_test.vh",
    "tests/data/tower_emp/CE_H_vfin_test.vh",
    "tests/data/tower_emp/parameters_E_vfin_test.vh",
    "tests/data/tower_emp/parameters_H_vfin_test.vh",
    "tests/data/tower_emp/low_energy_emp.txt",
    "tests/data/tower_emp/saturation_emp.txt",
    "tests/data/tower_emp/bounded_saturation_emp.txt",
    "tests/data/tower_emp/zero_emp.txt",
    "tests/data/tower_vfin/parameters_3_E_vFin.vh",
    "tests/data/tower_vfin/inputs_E_PRR_fullTest_max27b_9b_5e3m.txt",
    "tests/data/tower_vfin/CE_E_dummy_20x30_241217.vh",
    "tests/data/tower_vfin/parameters_3_H_vFin.vh",
    "tests/data/tower_vfin/inputs_H_PRR_fullTest_max27b.txt",
    "tests/data/tower_vfin/CE_H_dummy_20x30_241217.vh",
    "tools/apply_tower_emp_changes.py",
]
RETIRED = [
    "TPGStage1Emulation/TowerSumsFirmware.cpp",
    "TPGStage1Emulation/TowerSumsFirmware.h",
    "stage1-PRR/TowerPreEmulTest.cpp",
    "tests/test_tower_firmware.cpp",
]
IGNORE_LINES = [
    "!/tests/data/", "!/tests/data/tower_emp/",
    "!/tests/data/tower_emp/*.txt", "!/tests/data/tower_emp/*.vh",
    "!/tests/data/tower_vfin/", "!/tests/data/tower_vfin/*.txt", "!/tests/data/tower_vfin/*.vh",
]
ATTR_LINES = [
    "tests/data/tower_vfin/* -text",
    "tests/data/tower_vfin/inputs_E_PRR_fullTest_max27b_9b_5e3m.txt whitespace=cr-at-eol",
    "tests/data/tower_vfin/parameters_3_E_vFin.vh whitespace=-blank-at-eol",
    "tests/data/tower_vfin/inputs_H_PRR_fullTest_max27b.txt whitespace=cr-at-eol",
    "tests/data/tower_vfin/parameters_3_H_vFin.vh whitespace=-blank-at-eol",
]


def patched_makefile(content):
    for target in ("EmulTowerPRRTest.exe", "TowerPreEmulTest.exe"):
        pattern = r"(?m)^" + re.escape(target) + r":[^\n]*(?:\n\t[^\n]*)*(?:\n)?"
        matches = list(re.finditer(pattern, content))
        if len(matches) != 1:
            raise ValueError("Expected exactly one " + target + " target in Makefile")
        replacement = target + ":\n\t$(MAKE) -f Makefile.towers " + target + "\n"
        if ".PHONY: " + target not in content:
            replacement = ".PHONY: " + target + "\n" + replacement
        match = matches[0]
        content = content[:match.start()] + replacement + content[match.end():]
    return content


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
    for relative in FILES + RETIRED + ["Makefile", ".gitignore", ".gitattributes"]:
        destination = repository / relative
        if destination.is_symlink():
            parser.error("Refusing to replace a symbolic link: " + relative)
        if destination.exists() and not destination.is_file():
            parser.error("Target is not a regular file: " + relative)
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
    attributes = (repository / ".gitattributes").read_text() if (repository / ".gitattributes").exists() else ""
    missing_attrs = [line for line in ATTR_LINES if line not in attributes.splitlines()]
    if missing_attrs:
        attributes = attributes.rstrip("\n") + "\n\n# Preserve supplied vFin reference vectors byte for byte.\n" + "\n".join(missing_attrs) + "\n"
    if args.dry_run:
        print("Would install:")
        print("\n".join(FILES))
        print("Would back up and remove obsolete sources:")
        print("\n".join(RETIRED))
        print("Would update only the two tower driver targets in Makefile and append narrow test-data ignore/attribute rules.")
        return
    backup = Path(tempfile.mkdtemp(prefix="hgcal_tower_single_backup_", dir=str(Path.home())))
    replaced = []
    for relative in FILES + RETIRED + ["Makefile", ".gitignore", ".gitattributes"]:
        original = repository / relative
        if original.exists():
            saved = backup / relative
            saved.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(original, saved)
            replaced.append(relative)
    (backup / "manifest.json").write_text(json.dumps({
        "repository": str(repository), "replaced": replaced, "installed": FILES,
        "retired": RETIRED,
        "patched": ["Makefile", ".gitignore", ".gitattributes"],
    }, indent=2) + "\n")
    for relative in FILES:
        destination = repository / relative
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(package / relative, destination)
    for relative in RETIRED:
        obsolete = repository / relative
        if obsolete.exists():
            obsolete.unlink()
    (repository / "Makefile").write_text(makefile)
    (repository / ".gitignore").write_text(ignore)
    (repository / ".gitattributes").write_text(attributes)
    print("Original files saved to:", backup)
    print("Installed files:", len(FILES))
    print("Retired source files:", len([name for name in RETIRED if name in replaced]))
    print("Installed one E/H arithmetic implementation in TowerSums.cpp; local Makefile settings were preserved.")


if __name__ == "__main__":
    main()
