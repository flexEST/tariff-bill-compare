#!/bin/sh
set -eu
exe=$1
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
run() { "$exe" "$@" > "$dir/out" 2> "$dir/err"; }
fail() {
    needle=$1
    shift
    if run "$@"; then echo "unexpected success: $*" >&2; exit 1; fi
    grep -Fq "$needle" "$dir/err"
    test ! -s "$dir/out"
}
run 240 examples/meter.csv examples/flat.csv examples/peak.csv
grep -Fq 'energy_wh=2000 observed_minutes=180 gap_minutes=0' "$dir/out"
grep -Fq 'flat total=0.420000000 fixed=0.020000000 more_than_best=0.000000000' "$dir/out"
grep -Fq 'peak total=0.670000000 fixed=0.020000000 more_than_best=0.250000000' "$dir/out"
run -60 examples/meter.csv examples/flat.csv examples/peak.csv
grep -Fq 'peak total=0.220000000 fixed=0.020000000 more_than_best=0.000000000' "$dir/out"
printf 'utc_start_minute,duration_minutes,wh\n180,60,500\n0,120,100\n' > "$dir/gap"
run 0 "$dir/gap" examples/flat.csv examples/peak.csv
grep -Fq 'energy_wh=600 observed_minutes=180 gap_minutes=60' "$dir/out"
printf 'utc_start_minute,duration_minutes,wh\n0,120,100\n30,30,80\n' > "$dir/overlap"
fail 'overlapping' 0 "$dir/overlap" examples/flat.csv examples/peak.csv
printf 'utc_start_minute,duration_minutes,wh\n295,10,5\n' > "$dir/cross"
fail 'crosses different rates' 0 "$dir/cross" examples/flat.csv examples/peak.csv
printf 'utc_start_minute,duration_minutes,wh\n295,10,0\n' > "$dir/zero"
run 0 "$dir/zero" examples/flat.csv examples/peak.csv
grep -Fq 'peak total=0.020000000' "$dir/out"
printf 'utc_start_minute,duration_minutes,wh\n1430,20,500\n' > "$dir/midnight"
run 0 "$dir/midnight" examples/flat.csv examples/peak.csv
grep -Fq 'peak total=0.070000000' "$dir/out"
fail 'duplicate plan name' 0 examples/meter.csv examples/flat.csv examples/flat.csv
printf 'plan,broken,0\nlocal_start_minute,local_end_minute,micro_per_kwh\n0,100,1\n101,1440,2\n' > "$dir/broken"
fail 'without gaps or overlap' 0 examples/meter.csv examples/flat.csv "$dir/broken"
fail 'out-of-range integer' 841 examples/meter.csv examples/flat.csv examples/peak.csv
printf 'utc_start_minute,duration_minutes,wh\n0,1,-1\n' > "$dir/badwh"
fail 'out-of-range integer' 0 "$dir/badwh" examples/flat.csv examples/peak.csv
printf 'Passed 11 end-to-end scenarios.\n'
