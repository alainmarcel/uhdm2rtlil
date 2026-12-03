#!/usr/bin/env bash
# Run every checkrtl test.  Tests live in one subdirectory per rule
# (connectivity/, combloop/, cdc/ ...).  Each <dir>/<name>.ys loads a design
# and ends with `checkrtl ... -expect <rule> <n>`, so yosys itself fails when
# the findings are not the expected ones.  A script runs from its own
# directory, so it names its files without a path.
#
# A script that contains `read_uhdm @UHDM@` also goes through the UHDM
# frontend: Surelog compiles <name>.sv into a scratch directory and @UHDM@ is
# replaced by the database it wrote.  Such a test is skipped when Surelog or
# the uhdm2rtlil plugin has not been built.
#
# The tests check themselves.  Next to <name>.ys is <name>.expected: the
# report of every `checkrtl` run of the script (the clocks and resets, every
# violation, the counts), as the tool prints it.  A test passes when yosys
# succeeds AND the reports are the expected ones.  When they differ the
# difference is shown; look at it, then either fix the code or, if the new
# report is right, record it:
#
#   ./run_tests.sh --update [yosys] ...     rewrite every <name>.expected
#
# Numbers a frontend puts in the names it makes up (`$auto$...$12`) are not
# compared.
#
#   ./run_tests.sh [--update] [yosys] [checkrtl.so] [surelog] [uhdm2rtlil.so]
set -u
update=0
if [ "${1:-}" = "--update" ]; then
    update=1
    shift
fi
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
yosys=${1:-$root/out/current/bin/yosys}
plugin=${2:-$root/build/checkrtl.so}
surelog=${3:-$root/build/third_party/Surelog/bin/surelog}
uhdm_plugin=${4:-$root/build/uhdm2rtlil.so}
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
fail=0
no_clean_list() {
    sed '/^  no violation of:/,/^==== end of checkrtl report ====/{/^==== end of checkrtl report ====/!d}'
}
for path in "$here"/*/*.ys; do
    dir=$(dirname "$path")
    script=$(basename "$path")
    name=${script%.ys}
    label=$(basename "$dir")/$name
    cd "$dir" || exit 1
    mkdir -p "$scratch/$(basename "$dir")"
    plugins=(-m "$plugin")
    run=$script
    if grep -q '@UHDM@' "$script"; then
        if [ ! -x "$surelog" ] || [ ! -f "$uhdm_plugin" ]; then
            echo "SKIP $label  (needs Surelog and uhdm2rtlil.so)"
            continue
        fi
        mkdir -p "$scratch/$label"
        "$surelog" -parse -nobuiltin -nocache -DSYNTHESIS -d uhdm -sv "$name.sv" -o "$scratch/$label" \
            >"$scratch/$label.surelog.log" 2>&1
        uhdm=$scratch/$label/slpp_all/surelog.uhdm
        if [ ! -f "$uhdm" ]; then
            cp "$scratch/$label.surelog.log" "$name.log"
            echo "FAIL $label  (Surelog wrote no UHDM, see $dir/$name.log)"
            fail=1
            continue
        fi
        run=$scratch/$label.ys
        sed "s|@UHDM@|$uhdm|" "$script" >"$run"
        plugins+=(-m "$uhdm_plugin")
    fi
    if ! "$yosys" -q -l "$name.log" "${plugins[@]}" -s "$run" >"$scratch/$label.out" 2>&1; then
        cat "$scratch/$label.out" >>"$name.log"
        echo "FAIL $label  (see $dir/$name.log)"
        fail=1
        continue
    fi
    # The reports, without the numbers of generated names, and without the
    # list of the rules that found nothing ("no violation of: ..."): every
    # new rule would otherwise change every report.  An expected file
    # recorded before a rule existed still has the list; it is not compared.
    sed -n '/^==== checkrtl report ====/,/^==== end of checkrtl report ====/p' "$name.log" |
        sed -E 's/\$[0-9]+/$N/g; s/\.(cpp|cc|h):[0-9]+:/.\1:/g' | no_clean_list >"$scratch/$label.actual"
    if [ -f "$name.expected" ]; then
        no_clean_list <"$name.expected" >"$scratch/$label.expected"
    fi
    if [ $update = 1 ]; then
        if ! cmp -s "$scratch/$label.actual" "$scratch/$label.expected"; then
            cp "$scratch/$label.actual" "$name.expected"
            echo "UPDATED $label"
        else
            echo "PASS $label"
        fi
        rm -f "$name.log"
    elif [ ! -f "$name.expected" ]; then
        echo "FAIL $label  (no $name.expected; run with --update and check the result)"
        fail=1
    elif diff -u "$scratch/$label.expected" "$scratch/$label.actual" >"$scratch/$label.diff"; then
        echo "PASS $label"
        rm -f "$name.log"
    else
        echo "FAIL $label  (the report is not the expected one; < expected, > actual)"
        sed -n '3,60p' "$scratch/$label.diff"
        fail=1
    fi
done
exit $fail
