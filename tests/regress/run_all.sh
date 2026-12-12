#!/bin/bash
# Run every regression test (or the ones named): ./run_all.sh [t01 t05 ...]
cd "$(dirname "$0")"
source ./lib.sh
build_fakes || { echo "couldn't build the fake agents"; exit 2; }
TOTAL=0; FAILED_TESTS=()
for f in t*.sh; do
    name=${f%.sh}
    if [ $# -gt 0 ] && ! printf '%s\n' "$@" | grep -qx "${name%%_*}"; then continue; fi
    echo "$name"
    before=$FAILS
    hung="${TMPDIR:-/tmp}/c3_hung.$$"; rm -f "$hung"   # a test that hangs is stopped after 20 minutes and fails, said so; the rest go on
    ( sleep 1200; touch "$hung"; pkill -f 'c3code.exe'; pkill -f 'acc_probe.exe'; pkill -f 'uia_probe.exe'; pkill -f 'sr_check.exe' ) & watchdog=$!
    if ! source "./$f"; then echo "  FAIL  the test script itself failed (see above)"; FAILS=$((FAILS + 1)); fi   # a broken script is a failure, not a pass
    kill $watchdog 2>/dev/null; wait $watchdog 2>/dev/null
    if [ -e "$hung" ]; then echo "  FAIL  it hung for 20 minutes, so it was stopped"; FAILS=$((FAILS + 1)); rm -f "$hung"; fi
    TOTAL=$((TOTAL + 1))
    [ $FAILS -gt $before ] && FAILED_TESTS+=("$name")
done
echo
if [ ${#FAILED_TESTS[@]} -eq 0 ]; then echo "All $TOTAL tests passed."; else echo "${#FAILED_TESTS[@]} of $TOTAL tests failed: ${FAILED_TESTS[*]}"; exit 1; fi
