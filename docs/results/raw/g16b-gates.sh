#!/bin/bash
# G16b: mutation checks for the mate-stop tests, then the full suite on every
# configuration. Restores search.cpp whatever happens.
set -u
cd /mnt/c/Users/tahir/projects/horizon
F=engine/src/search/search.cpp
cp $F /tmp/search.cpp.keep
restore() { cp /tmp/search.cpp.keep $F; }
trap restore EXIT
run_mut() {
    echo "== mutation: $1"
    cp /tmp/search.cpp.keep $F
    sed -i "s/VALUE_MATE - std::abs(score) <= depth)/$2)/" $F
    diff /tmp/search.cpp.keep $F | grep '^>' 
    HORIZON_BUILD_DIR=mutant scripts/build.sh Release > /tmp/mut.log 2>&1 || { echo build failed; tail -5 /tmp/mut.log; }
    build/mutant/tests/horizon_tests -tc="on a clock*" 2>&1 | grep -E 'ERROR|test cases|assertions|Status' | cut -c1-160
}
run_mut "the old code (any mate stops)" "true"
run_mut "the stop removed (no mate stops)" "false"
restore
echo "== source restored: $(cmp /tmp/search.cpp.keep $F && echo identical)"
rm -rf build/mutant
for cfg in Release Debug Sanitize; do
    echo "== ctest $cfg"
    scripts/test.sh $cfg 2>&1 | tail -3 | cut -c1-160
done
echo "== flakiness: the new tests 20 times, Release"
fails=0
for i in $(seq 20); do build/Release/tests/horizon_tests -tc="on a clock*" > /dev/null 2>&1 || fails=$((fails+1)); done
echo "failures: $fails of 20"
echo "== bench"
build/Release/horizon bench 13 | tail -3
