#!/usr/bin/env bash
set -euo pipefail
test_directory=$(mktemp -d "${TMPDIR:-/tmp}/tower_cli_XXXXXX")
trap 'rm -rf -- "$test_directory"' EXIT
binary=./EmulTowerPRRTest.exe
fixtures=tests/data/tower_emp

expect_status() {
  local expected=$1 actual=0
  shift
  "$@" >"$test_directory/command.log" 2>&1 || actual=$?
  if [[ $actual -ne $expected ]]; then
    cat "$test_directory/command.log"
    printf 'Expected exit %s, got %s\n' "$expected" "$actual" >&2
    exit 1
  fi
}

expect_status 0 "$binary" --help
expect_status 2 "$binary" --input-ignore-e 10
expect_status 2 "$binary" --trim-bits 0
expect_status 2 "$binary" --trim-bits 24
expect_status 2 "$binary" --sum-kept-bits 18
expect_status 2 "$binary" --input-msb-e 16
expect_status 2 "$binary" --input-msb-e 27
expect_status 2 "$binary" --sum-msb-e 17
expect_status 2 "$binary" --input-overflow unknown
expect_status 2 "$binary" --input-msb-e 17 --input-ignore-e 9
expect_status 2 "$binary" --max-bx 0
expect_status 2 "$binary" --unknown 1
expect_status 1 "$binary" --input "$test_directory/missing.txt"

expect_status 0 "$binary" --input "$fixtures/low_energy_emp.txt" \
  --map-e "$fixtures/CE_E_test.vh" --map-h "$fixtures/CE_H_test.vh" --output "$test_directory/low" --trace
awk -F, 'NR>1 { if ($6!=$8 || $17+$18+$19+$20+$21!=0 || $24!=1 || $12<=0) exit 1; n++ }
          END { if (n!=64) exit 1 }' "$test_directory/low/energy.csv"
test -s "$test_directory/low/input_trace.csv"
# Named MSB parameters must agree with the older ignored-high-bit parameters.
expect_status 0 "$binary" --input "$fixtures/low_energy_emp.txt" \
  --map-e "$fixtures/CE_E_test.vh" --map-h "$fixtures/CE_H_test.vh" --output "$test_directory/msb" \
  --trim-bits 14 --input-msb-e 17 --input-msb-h 17 --sum-msb-e 18 --sum-msb-h 18
cmp "$test_directory/low/energy.csv" "$test_directory/msb/energy.csv"
cmp "$test_directory/low/ptt_E.csv" "$test_directory/msb/ptt_E.csv"
cmp "$test_directory/low/ptt_H.csv" "$test_directory/msb/ptt_H.csv"
awk -F, 'NR>1 && $6==1 { if ($15!=int($10/16) || $16!=$10-16*$15) exit 1; n++ }
          END { if (n==0) exit 1 }' "$test_directory/low/input_trace.csv"

expect_status 0 "$binary" --input "$fixtures/low_energy_emp.txt" \
  --map-e "$fixtures/CE_E_test.vh" --map-h "$fixtures/CE_H_test.vh" --output "$test_directory/low" \
  --first-bx 4 --max-bx 2 --input-ignore-e 8 --input-ignore-h 8 --sum-ignore-e 1 --sum-ignore-h 3
test ! -e "$test_directory/low/input_trace.csv"
awk -F, 'NR>1 { if ($1<4 || $1>5 || $24!=4) exit 1; n++ }
          END { if (n!=4) exit 1 }' "$test_directory/low/energy.csv"

# The default rejects out-of-range data; partial output has no success metadata.
expect_status 1 "$binary" --input "$fixtures/saturation_emp.txt" \
  --map-e "$fixtures/CE_E_test.vh" --map-h "$fixtures/CE_H_test.vh" --output "$test_directory/high"
test ! -e "$test_directory/high/run.json"
expect_status 0 "$binary" --input "$fixtures/saturation_emp.txt" \
  --map-e "$fixtures/CE_E_test.vh" --map-h "$fixtures/CE_H_test.vh" --output "$test_directory/high" \
  --input-overflow saturate
awk -F, 'NR>1 { if ($17<=0 || $18<=0) exit 1; if ($4=="H" && $20!=1) exit 1; n++ }
          END { if (n!=4) exit 1 }' "$test_directory/high/energy.csv"
# These large inputs still satisfy the new 27-bit precondition.
expect_status 0 "$binary" --input "$fixtures/bounded_saturation_emp.txt" \
  --map-e "$fixtures/CE_E_test.vh" --map-h "$fixtures/CE_H_test.vh" --output "$test_directory/bounded"
awk -F, 'NR>1 { if ($17!=0 || $18<=0 || $26>=134217728) exit 1;
                 if ($4=="H" && $20!=1) exit 1; n++ }
          END { if (n!=4) exit 1 }' "$test_directory/bounded/energy.csv"
expect_status 0 "$binary" --input "$fixtures/zero_emp.txt" \
  --map-e "$fixtures/CE_E_test.vh" --map-h "$fixtures/CE_H_test.vh" --output "$test_directory/zero"
awk -F, 'NR>1 { if ($6!=0 || $12!=0 || $14!="" || $16!="") exit 1; n++ }
          END { if (n!=2) exit 1 }' "$test_directory/zero/energy.csv"
expect_status 2 "$binary" --input "$fixtures/low_energy_emp.txt" \
  --map-e "$fixtures/CE_E_test.vh" --map-h "$fixtures/CE_H_test.vh" --first-bx 999
printf 'CLI, CSV, MSB aliases, X extraction, 27-bit policy, scaling and saturation checks passed\n'
