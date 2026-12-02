#!/usr/bin/env bash
# Run every checkrtl test script in this directory.  Each <name>.ys loads a
# design and ends with `checkrtl ... -expect <rule> <n>`, so yosys itself
# fails when the findings are not the expected ones.
#
# A script that contains `read_uhdm @UHDM@` also goes through the UHDM
# frontend: Surelog compiles <name>.sv into a scratch directory and @UHDM@ is
# replaced by the database it wrote.  Such a test is skipped when Surelog or
# the uhdm2rtlil plugin has not been built.
#
#   ./run_tests.sh [yosys] [checkrtl.so] [surelog] [uhdm2rtlil.so]
set -u
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
yosys=${1:-$root/out/current/bin/yosys}
plugin=${2:-$root/build/checkrtl.so}
surelog=${3:-$root/build/third_party/Surelog/bin/surelog}
uhdm_plugin=${4:-$root/build/uhdm2rtlil.so}
cd "$here" || exit 1
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
fail=0
for script in *.ys; do
    name=${script%.ys}
    plugins=(-m "$plugin")
    run=$script
    if grep -q '@UHDM@' "$script"; then
        if [ ! -x "$surelog" ] || [ ! -f "$uhdm_plugin" ]; then
            echo "SKIP $name  (needs Surelog and uhdm2rtlil.so)"
            continue
        fi
        "$surelog" -parse -nobuiltin -nocache -DSYNTHESIS -d uhdm -sv "$name.sv" -o "$scratch/$name" \
            >"$scratch/$name.surelog.log" 2>&1
        uhdm=$scratch/$name/slpp_all/surelog.uhdm
        if [ ! -f "$uhdm" ]; then
            cp "$scratch/$name.surelog.log" "$name.log"
            echo "FAIL $name  (Surelog wrote no UHDM, see $here/$name.log)"
            fail=1
            continue
        fi
        run=$scratch/$script
        sed "s|@UHDM@|$uhdm|" "$script" >"$run"
        plugins+=(-m "$uhdm_plugin")
    fi
    if "$yosys" -q "${plugins[@]}" -s "$run" >"$name.log" 2>&1; then
        echo "PASS $name"
        rm -f "$name.log"
    else
        echo "FAIL $name  (see $here/$name.log)"
        fail=1
    fi
done
exit $fail
