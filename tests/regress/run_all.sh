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
    if ! source "./$f"; then echo "  FAIL  the test script itself failed (see above)"; FAILS=$((FAILS + 1)); fi   # a broken script is a failure, not a pass
    TOTAL=$((TOTAL + 1))
    [ $FAILS -gt $before ] && FAILED_TESTS+=("$name")
done
echo
if [ ${#FAILED_TESTS[@]} -eq 0 ]; then echo "All $TOTAL tests passed."; else echo "${#FAILED_TESTS[@]} of $TOTAL tests failed: ${FAILED_TESTS[*]}"; exit 1; fi
