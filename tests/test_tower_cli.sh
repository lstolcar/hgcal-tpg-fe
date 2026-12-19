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
expect_status 2 "$binary" --input-ignore-e 14
expect_status 2 "$binary" --trim-bits 0
expect_status 2 "$binary" --trim-bits 24
expect_status 2 "$binary" --sum-kept-bits 18
expect_status 2 "$binary" --input-msb-e 12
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

# Parameter-file mode: independent E=18 and H=15 integer widths.
profile_e="$fixtures/parameters_E_vfin_test.vh"
profile_h="$fixtures/parameters_H_vfin_test.vh"
expect_status 2 "$binary" --parameters-e "$profile_e"
expect_status 2 "$binary" --parameters-h "$profile_h"
expect_status 2 "$binary" --parameters-e '' --parameters-h "$profile_h"
expect_status 2 "$binary" --parameters-e "$profile_e" --parameters-h "$profile_h" --trim-bits 14
expect_status 2 "$binary" --sum-msb-e 18 --parameters-h "$profile_h" --parameters-e "$profile_e"
expect_status 1 "$binary" --parameters-e "$test_directory/missing.vh" --parameters-h "$profile_h"
expect_status 0 "$binary" --input "$fixtures/low_energy_emp.txt" \
  --map-e "$fixtures/CE_E_test.vh" --map-h "$fixtures/CE_H_vfin_test.vh" \
  --parameters-e "$profile_e" --parameters-h "$profile_h" --trace --output "$test_directory/profiles"
awk -F, 'NR>1 { if ($4=="E" && $24!=512) exit 1; if ($4=="H" && $24!=4096) exit 1; n++ }
          END { if (n!=64) exit 1 }' "$test_directory/profiles/energy.csv"
grep -q '"configuration_source": "parameter_files"' "$test_directory/profiles/run.json"
grep -q '"input_overflow": "saturate"' "$test_directory/profiles/run.json"
grep -q '"input_e": {"input_bits": 27, "output_bits": 22' "$test_directory/profiles/run.json"
grep -q '"input_h": {"input_bits": 27, "output_bits": 19' "$test_directory/profiles/run.json"

# Decode the first EMP packet into binary inputs and run the standalone driver.
# This compares both input front ends using identical codes, maps and profiles.
awk -F, 'function bits(v,n, s,j) { s=""; for(j=0;j<n;j++){s=(v%2) s;v=int(v/2)};return s }
  NR>1 && $1==0 && $3=="E" { print bits($7,8) }' \
  "$test_directory/profiles/input_trace.csv" > "$test_directory/decoded_e.txt"
awk -F, 'function bits(v,n, s,j) { s=""; for(j=0;j<n;j++){s=(v%2) s;v=int(v/2)};return s }
  NR>1 && $1==0 && $3=="H" { printf "%s%s",bits($7,9),($5==5 ? "\n" : " ") }' \
  "$test_directory/profiles/input_trace.csv" > "$test_directory/decoded_h.txt"
expect_status 0 ./EmulTowerVFinTest.exe --region E --input "$test_directory/decoded_e.txt" \
  --parameters "$profile_e" --map "$fixtures/CE_E_test.vh" --output "$test_directory/direct_e"
expect_status 0 ./EmulTowerVFinTest.exe --region H --input "$test_directory/decoded_h.txt" \
  --parameters "$profile_h" --map "$fixtures/CE_H_vfin_test.vh" --output "$test_directory/direct_h"
for region in E H; do
  if [[ $region == E ]]; then direct="$test_directory/direct_e"; else direct="$test_directory/direct_h"; fi
  awk -F, -v region="$region" 'NR>1 && $1==0 && $3==region { print $9 }' \
    "$test_directory/profiles/tower_trace.csv" > "$test_directory/emp_integer.txt"
  awk -F, -v region="$region" 'NR>1 && $1==0 && $3==region { print $10 }' \
    "$test_directory/profiles/tower_trace.csv" > "$test_directory/emp_code.txt"
  cmp "$test_directory/emp_integer.txt" "$direct/rezultati_${region}_cpp_integer.txt"
  cmp "$test_directory/emp_code.txt" "$direct/rezultati_${region}_cpp.txt"
done

# Option order does not change file-configured windows or overflow policy.
expect_status 0 "$binary" --parameters-h "$profile_h" --input-overflow saturate --parameters-e "$profile_e" \
  --input "$fixtures/low_energy_emp.txt" --map-e "$fixtures/CE_E_test.vh" --map-h "$fixtures/CE_H_vfin_test.vh" \
  --output "$test_directory/profiles_reordered"
cmp "$test_directory/profiles/energy.csv" "$test_directory/profiles_reordered/energy.csv"
expect_status 0 "$binary" --input "$fixtures/saturation_emp.txt" --map-e "$fixtures/CE_E_test.vh" \
  --map-h "$fixtures/CE_H_vfin_test.vh" --parameters-e "$profile_e" --parameters-h "$profile_h" \
  --output "$test_directory/profile_high"
grep -q '"input_overflow": "saturate"' "$test_directory/profile_high/run.json"
awk -F, 'NR>1 && $4=="E" { if ($17<=0 || $21<=0) exit 1; n++ }
          END { if (!n) exit 1 }' "$test_directory/profile_high/energy.csv"
expect_status 1 "$binary" --input-overflow reject --input "$fixtures/saturation_emp.txt" \
  --map-e "$fixtures/CE_E_test.vh" --map-h "$fixtures/CE_H_vfin_test.vh" \
  --parameters-e "$profile_e" --parameters-h "$profile_h" --output "$test_directory/profile_high"
test ! -e "$test_directory/profile_high/run.json"
# Both input and output dimensions in the files must match the maps.
expect_status 2 "$binary" --input "$fixtures/low_energy_emp.txt" --map-e "$fixtures/CE_E_test.vh" \
  --map-h "$fixtures/CE_H_vfin_test.vh" --parameters-e tests/data/tower_vfin/parameters_3_E_vFin.vh \
  --parameters-h "$profile_h" --output "$test_directory/wrong_e_dimensions"
expect_status 2 "$binary" --input "$fixtures/low_energy_emp.txt" --map-e "$fixtures/CE_E_test.vh" \
  --map-h "$fixtures/CE_H_vfin_test.vh" --parameters-e "$profile_e" \
  --parameters-h tests/data/tower_vfin/parameters_3_H_vFin.vh --output "$test_directory/wrong_h_dimensions"
sed 's/NUM_OUTPUTS_E = 1/NUM_OUTPUTS_E = 2/' "$profile_e" > "$test_directory/wrong_outputs.vh"
expect_status 2 "$binary" --input "$fixtures/low_energy_emp.txt" --map-e "$fixtures/CE_E_test.vh" \
  --map-h "$fixtures/CE_H_vfin_test.vh" --parameters-e "$test_directory/wrong_outputs.vh" \
  --parameters-h "$profile_h" --output "$test_directory/wrong_output_dimensions"
# Actual supplied profiles match the full 60-pair repository EMP layout.
expect_status 0 "$binary" --input input/stage1-PRR/EMPSample/rx_summary_60.txt \
  --parameters-e tests/data/tower_vfin/parameters_3_E_vFin.vh \
  --parameters-h tests/data/tower_vfin/parameters_3_H_vFin.vh --max-bx 1 \
  --output "$test_directory/full_profiles"
awk -F, 'NR>1 { if ($4=="E" && $24!=512) exit 1; if ($4=="H" && $24!=4096) exit 1; n++ }
          END { if (n!=2) exit 1 }' "$test_directory/full_profiles/energy.csv"
grep -q '"output_scale_e": 512' "$test_directory/full_profiles/run.json"
grep -q '"output_scale_h": 4096' "$test_directory/full_profiles/run.json"
printf 'EMP CLI: legacy options, independent E/H parameter files, front-end equivalence, policies and dimensions passed\n'
