#!/usr/bin/env bash
set -euo pipefail
test_directory=$(mktemp -d "${TMPDIR:-/tmp}/tower_vfin_cli_XXXXXX")
trap 'rm -rf -- "$test_directory"' EXIT
binary=./EmulTowerVFinTest.exe
fixtures=tests/data/tower_vfin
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
expect_status 2 "$binary" --unknown value
expect_status 2 "$binary" --output "$fixtures"
mkdir "$test_directory/data"
cp "$fixtures"/*.vh "$fixtures"/inputs_*.txt "$test_directory/data/"
# Only input, mapping and parameters are present. No expected outputs exist.
expect_status 0 "$binary" --data-dir "$test_directory/data" --output "$test_directory/first" --trace
for file in rezultati_E_cpp{,_integer,_integer_bin,_4e4m}.txt; do
  test "$(wc -l < "$test_directory/first/$file")" -eq 600
done
test "$(wc -l < "$test_directory/first/tower_trace.csv")" -eq 601
test "$(wc -l < "$test_directory/first/input_trace.csv")" -eq 121
# Deliberately corrupt files under the old result names must have no effect.
for file in rezultati_E_vFin{,_integer,_integer_bin,_4e4m}.txt; do
  printf 'deliberately invalid contents\n' > "$test_directory/data/$file"
done
expect_status 0 "$binary" --data-dir "$test_directory/data" --output "$test_directory/second"
for file in rezultati_E_cpp{,_integer,_integer_bin,_4e4m}.txt; do
  cmp "$test_directory/first/$file" "$test_directory/second/$file"
done
test ! -e "$test_directory/second/comparison.csv"
test ! -e "$test_directory/second/tower_trace.csv"
# Arbitrary replacement inputs: all zeros and every channel at the maximum code.
awk 'BEGIN { for (i=0;i<120;i++) print "000000000" }' > "$test_directory/zero.txt"
expect_status 0 "$binary" --input "$test_directory/zero.txt" --output "$test_directory/zero"
awk '$0!=0 { exit 1 }' "$test_directory/zero/rezultati_E_cpp_integer.txt"
awk 'BEGIN { for (i=0;i<120;i++) print "011111111" }' > "$test_directory/high.txt"
expect_status 0 "$binary" --input "$test_directory/high.txt" --output "$test_directory/high"
grep -q '"saturated_27": 120' "$test_directory/high/run.json"
awk '$0<0 || $0>524287 { exit 1 } $0>0 { n++ } END { if (!n) exit 1 }' \
  "$test_directory/high/rezultati_E_cpp_integer.txt"
# A different number of inputs/outputs is accepted when the files agree.
sed -e 's/NUM_DOUBLESTREAMS_IN_E = 120/NUM_DOUBLESTREAMS_IN_E = 1/' \
    -e 's/NUM_OUTPUTS_E = 600/NUM_OUTPUTS_E = 1/' \
    "$fixtures/parameters_3_E_vFin.vh" > "$test_directory/single.vh"
printf '/* num inputs = 1 */\n/* num outputs = 1 */\n/* out0000 */ 1,0,16,\n' > "$test_directory/single_map.vh"
printf '011111111\n' > "$test_directory/single_input.txt"
expect_status 0 "$binary" --parameters "$test_directory/single.vh" --map "$test_directory/single_map.vh" \
  --input "$test_directory/single_input.txt" --output "$test_directory/single"
test "$(wc -l < "$test_directory/single/rezultati_E_cpp_integer.txt")" -eq 1
sed 's/TOTAL_SUM_BITS_E = 18+1/TOTAL_SUM_BITS_E = 18/' "$fixtures/parameters_3_E_vFin.vh" > "$test_directory/narrow.vh"
expect_status 2 "$binary" --parameters "$test_directory/narrow.vh" --output "$test_directory/narrow"
grep -q "too small for this mapping" "$test_directory/command.log"

# CE-H uses only its three input files: 180 double streams -> 360 channels x 6.
expect_status 2 "$binary" --region unknown
mkdir "$test_directory/h_data"
cp "$fixtures/parameters_3_H_vFin.vh" "$fixtures/CE_H_dummy_20x30_241217.vh" \
   "$fixtures/inputs_H_PRR_fullTest_max27b.txt" "$test_directory/h_data/"
expect_status 0 "$binary" --region H --data-dir "$test_directory/h_data" --output "$test_directory/h_first" --trace
for file in rezultati_H_cpp{,_integer,_integer_bin,_4e4m}.txt; do
  test "$(wc -l < "$test_directory/h_first/$file")" -eq 600
done
test "$(wc -l < "$test_directory/h_first/input_trace.csv")" -eq 2161
test "$(wc -l < "$test_directory/h_first/tower_trace.csv")" -eq 601
grep -q '"input_channels": 360' "$test_directory/h_first/run.json"
grep -q '"input_count": 2160' "$test_directory/h_first/run.json"
grep -q '"output_scale": 4096' "$test_directory/h_first/run.json"
for file in rezultati_H_vFin{,_integer,_integer_bin,_4e4m}.txt; do
  printf 'deliberately invalid contents\n' > "$test_directory/h_data/$file"
done
expect_status 0 "$binary" --region H --data-dir "$test_directory/h_data" --output "$test_directory/h_second"
for file in rezultati_H_cpp{,_integer,_integer_bin,_4e4m}.txt; do
  cmp "$test_directory/h_first/$file" "$test_directory/h_second/$file"
done
awk 'BEGIN { for (i=0;i<360;i++) print "000000000 000000000 000000000 000000000 000000000 000000000" }' > "$test_directory/h_zero.txt"
expect_status 0 "$binary" --region H --input "$test_directory/h_zero.txt" --output "$test_directory/h_zero"
awk '$0!=0 { exit 1 }' "$test_directory/h_zero/rezultati_H_cpp_integer.txt"
awk 'BEGIN { for (i=0;i<360;i++) print "111111111 111111111 111111111 111111111 111111111 111111111" }' > "$test_directory/h_high.txt"
expect_status 0 "$binary" --region H --input "$test_directory/h_high.txt" --output "$test_directory/h_high"
grep -q '"saturated_27": 2160' "$test_directory/h_high/run.json"
sed -e 's/NUM_DOUBLESTREAMS_IN_H = 180/NUM_DOUBLESTREAMS_IN_H = 1/' \
    -e 's/NUM_OUTPUTS_H = 600/NUM_OUTPUTS_H = 1/' \
    "$fixtures/parameters_3_H_vFin.vh" > "$test_directory/h_single.vh"
printf '/* num inputs = 2 */\n/* num outputs = 1 */\n/* out0000 */ 2,0,5,8,1,0,8,\n' > "$test_directory/h_single_map.vh"
printf '000000001 000000010 000000011 000000100 000000101 000000110\n111111111 000000000 000000000 000000000 000000000 000000000\n' > "$test_directory/h_single_input.txt"
expect_status 0 "$binary" --region H --parameters "$test_directory/h_single.vh" --map "$test_directory/h_single_map.vh" \
  --input "$test_directory/h_single_input.txt" --output "$test_directory/h_single"
test "$(wc -l < "$test_directory/h_single/rezultati_H_cpp_integer.txt")" -eq 1
sed 's/TOTAL_SUM_BITS_H = 15+4/TOTAL_SUM_BITS_H = 15+3/' "$fixtures/parameters_3_H_vFin.vh" > "$test_directory/h_narrow.vh"
expect_status 2 "$binary" --region H --parameters "$test_directory/h_narrow.vh" --output "$test_directory/h_narrow"
grep -q "too small for this mapping" "$test_directory/command.log"
printf 'E/H vFin CLI: independent outputs, zeros, maximum codes, H channel/word layout and variable dimensions passed\n'
