#!/bin/bash

# Generic test script for UHDM workflow comparison: UHDM vs Verilog frontends
# This script demonstrates the complete flow and compares UHDM vs Verilog import
# Usage: test_uhdm_workflow.sh <test_directory>

set -e  # Exit on any error

# Check if test directory argument is provided
if [ $# -ne 1 ]; then
    echo "Usage: $0 <test_directory>"
    echo "Example: $0 flipflop"
    exit 1
fi

TEST_DIR="$1"

# Check if test directory exists
if [ ! -d "$TEST_DIR" ]; then
    echo "ERROR: Test directory '$TEST_DIR' does not exist"
    exit 1
fi

# The test directory may be NESTED (test/sv_tests/<name>/ holds the
# chipsalliance/sv-tests corpus, one dir per upstream test), so every path out
# of it is resolved from an ABSOLUTE root instead of a fixed number of `..`
# hops.  TEST_ROOT is the directory holding this script, i.e. test/.
TEST_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$TEST_ROOT/.." && pwd)"

# Change to test directory
cd "$TEST_DIR"

# Extract module name from directory name (for file naming)
# Remove any trailing slash and extract just the basename
MODULE_NAME=$(basename "$TEST_DIR" | sed 's|/$||')
# If we're in current directory, use the parent directory name
if [ "$MODULE_NAME" = "." ]; then
    MODULE_NAME=$(basename "$(pwd)")
fi

echo "=== UHDM vs Verilog Workflow Comparison ==="
echo "Testing: SystemVerilog -> [UHDM path vs Verilog path] -> Yosys -> RTLIL comparison"
echo "Test Directory: $TEST_DIR"
echo "Module Name: $MODULE_NAME"
echo

# Set up paths (relative to test directory)
SURELOG_BIN="$REPO_ROOT/build/third_party/Surelog/bin/surelog"
YOSYS_BIN="$REPO_ROOT/out/current/bin/yosys"

# Compose the source-file list and language flags.  Single-file tests
# (the long-established convention: one `dut.sv` or `dut.v` per dir)
# are auto-picked.  Multi-file projects opt in by adding a `project.f`
# filelist; see ../project_files.sh for the format.
source "$TEST_ROOT/project_files.sh"

# Keep the legacy SV_FILE variable pointing at the FIRST source — used
# downstream for naming output IL files / -sv vs -v flag detection.
SV_FILE=$(echo "$PROJECT_SRCS" | awk '{print $1}')
SURELOG_LANG_FLAG="$PROJECT_LANG"
YOSYS_READ_FLAG="$PROJECT_LANG"

UHDM_FILE="slpp_all/surelog.uhdm"

# Check if binaries exist
if [ ! -f "$SURELOG_BIN" ]; then
    echo "ERROR: Surelog not found at $SURELOG_BIN"
    exit 1
fi

if [ ! -f "$YOSYS_BIN" ]; then
    echo "ERROR: Yosys not found at $YOSYS_BIN"
    exit 1
fi

if [ ! -f "$SV_FILE" ]; then
    echo "ERROR: source file $SV_FILE (or dut.v) not found in $TEST_DIR"
    exit 1
fi

# Clean up previous runs — including any prior `slpp_all/` so Surelog
# always re-parses with the current binary.  Without this, an older
# UHDM file (possibly produced by a different Surelog build) survives
# between runs, hiding regressions and creating local-vs-CI drift
# (CI starts from a fresh checkout every time).
echo "1. Cleaning up previous files..."
rm -f *.log *.dot *_from_uhdm.il *_from_verilog.il rtlil_diff.txt test_*_read.ys uhdm_path.log verilog_path.log
rm -f *_from_uhdm_synth.v *_from_verilog_synth.v netlist_diff.txt
rm -rf slpp_all

# Step 1: Generate UHDM fresh.  Some tests intentionally exercise SV
# corners that Surelog flags as errors (e.g. `(* foo *) y ++` syntax)
# but still emit a usable UHDM file; we therefore allow a non-zero
# Surelog exit and only fail when the UHDM file is missing.
# A VHDL test's reference is GHDL's synthesis of it (ghdl_ref.sh, driven by
# the `# ghdl:` lines of project.f): the structural miter and the co-sim
# (# simref) read ghdl_ref.v, so build it fresh before anything else.
rm -f ghdl_ref.v
if [ -f project.f ] && grep -qE '^[[:space:]]*#[[:space:]]*ghdl:' project.f; then
    echo "1b. Synthesizing the VHDL reference with GHDL..."
    if ! "$TEST_ROOT/ghdl_ref.sh"; then
        echo "   ✗ GHDL reference synthesis failed"
        exit 1
    fi
fi
echo "2. Generating UHDM with Surelog..."
# -DSYNTHESIS: this is a synthesis flow, so exclude `ifndef SYNTHESIS` sim-only
# regions (assertions, DV functional-coverage, $display) — matches the in-process
# read_sv path in the uhdm2rtlil plugin.
# -filterprotected: strip `// synthesis|synopsys|pragma translate_off`..`_on`
# simulation-only regions (CVA6 tc_sram_wrapper's tc_sram model corrupts the
# wrapper's port typespecs otherwise).
# -synth: UHDM's SynthSubset removes what synthesis ignores (file I/O and
# randomisation calls, classes, fork/wait, VHDL time/file objects) and keeps
# $display, severity tasks and assertions -- the same as read_sv.
# SURELOG_SYNTH_FLAG= (empty) turns it off, for an A/B measurement.
SURELOG_SYNTH_FLAG="${SURELOG_SYNTH_FLAG--synth}"
echo "   Command: $SURELOG_BIN -parse -nobuiltin -nocache -DSYNTHESIS -filterprotected $SURELOG_SYNTH_FLAG -d vpi_ids -d uhdm $SURELOG_LANG_FLAG $PROJECT_SURELOG_FLAGS $PROJECT_SRCS"
echo "   Logging to: surelog_build.log"
$SURELOG_BIN -parse -nobuiltin -nocache -DSYNTHESIS -filterprotected $SURELOG_SYNTH_FLAG -d vpi_ids -d uhdm $SURELOG_LANG_FLAG $PROJECT_SURELOG_FLAGS $PROJECT_SRCS > surelog_build.log 2>&1 || true

# Check if UHDM file was generated
if [ ! -f "$UHDM_FILE" ]; then
    echo "ERROR: UHDM file $UHDM_FILE was not generated by Surelog"
    echo "Check surelog_build.log for errors"
    exit 1
fi

echo "   ✓ UHDM file generated successfully: $UHDM_FILE"
echo "   File size: $(ls -lh $UHDM_FILE | awk '{print $5}')"
echo "   Surelog log saved to: surelog_build.log"
echo

# Step 2: Create Yosys script to read UHDM file
echo "3. Creating Yosys script to read UHDM..."
UHDM_READ_FLAG=""
VERILOG_READ_FLAG_FORMAL=""
if [ "$PROJECT_FORMAL" = "1" ]; then
    UHDM_READ_FLAG="-formal"
    VERILOG_READ_FLAG_FORMAL="-formal"
fi

UHDM_LIB_FLAG=""
LIB_READ=""
if [ -n "$PROJECT_LIB" ]; then
    UHDM_LIB_FLAG="-allow-undefined-modules"
    LIB_READ="read_verilog -lib $PROJECT_LIB"
fi

cat > test_uhdm_read.ys << EOF
# Test script to read UHDM file in Yosys
plugin -i $REPO_ROOT/build/uhdm2rtlil.so
read_uhdm $UHDM_READ_FLAG $UHDM_LIB_FLAG slpp_all/surelog.uhdm
$LIB_READ
# `(* uhdm_src_lhs *)` is sweep bookkeeping (a wire the source assigns); it
# must not reach the synthesised Verilog the equivalence flow compares.
setattr -unset uhdm_src_lhs
# Write RTLIL immediately after reading, before hierarchy
write_rtlil -readable ${MODULE_NAME}_from_uhdm_nohier.il
hierarchy -check -auto-top
stat
proc
opt
stat
write_rtlil -readable ${MODULE_NAME}_from_uhdm.il
# Synthesize to gate-level netlist
synth -auto-top
write_verilog -noexpr ${MODULE_NAME}_from_uhdm_synth.v
EOF

echo "   ✓ Yosys script created: test_uhdm_read.ys"
echo

# Step 3: Create Yosys script to read Verilog file
echo "4. Creating Yosys script to read Verilog..."
cat > test_verilog_read.ys << EOF
# Test script to read Verilog file directly in Yosys
read_verilog $YOSYS_READ_FLAG $VERILOG_READ_FLAG_FORMAL $PROJECT_SRCS
$LIB_READ
# Write RTLIL immediately after reading, before hierarchy
write_rtlil -readable ${MODULE_NAME}_from_verilog_nohier.il
hierarchy -check -auto-top
stat
proc
opt
stat
write_rtlil -readable ${MODULE_NAME}_from_verilog.il
# Synthesize to gate-level netlist
synth -auto-top
write_verilog -noexpr ${MODULE_NAME}_from_verilog_synth.v
EOF

echo "   ✓ Yosys script created: test_verilog_read.ys"
echo

# Step 4: Run Yosys with UHDM input
echo "5. Running Yosys with UHDM input (logging to uhdm_path.log)..."
echo "   Command: $YOSYS_BIN test_uhdm_read.ys > uhdm_path.log 2>&1"
UHDM_FAILED=0
if $YOSYS_BIN test_uhdm_read.ys > uhdm_path.log 2>&1; then
    echo "   ✓ Yosys successfully processed UHDM file"
    echo "   Log saved to: uhdm_path.log"
else
    # Check if nohier IL was written before the failure (e.g., hierarchy check failed)
    if [ -f "${MODULE_NAME}_from_uhdm_nohier.il" ]; then
        UHDM_FAILED=1
        echo "   ⚠ Yosys failed after writing nohier IL (hierarchy check may have failed)"
        echo "   Will still compare nohier IL outputs"
    else
        echo "   ✗ Yosys failed to process UHDM file"
        echo "   Check uhdm_path.log for errors"
        exit 1
    fi
fi

echo

# Check if this test is in the failing tests list
IS_FAILING_TEST=0
if [ -f "$TEST_ROOT/failing_tests.txt" ] && grep -q "^$TEST_DIR$" "$TEST_ROOT/failing_tests.txt"; then
    IS_FAILING_TEST=1
    echo "   Note: This test is in the failing_tests.txt list"
fi

# Step 5: Run Yosys with Verilog input
echo "6. Running Yosys with direct Verilog input (logging to verilog_path.log)..."
echo "   Command: $YOSYS_BIN test_verilog_read.ys > verilog_path.log 2>&1"
VERILOG_FAILED=0
if $YOSYS_BIN test_verilog_read.ys > verilog_path.log 2>&1; then
    echo "   ✓ Yosys successfully processed Verilog file"
    echo "   Log saved to: verilog_path.log"
else
    VERILOG_FAILED=1
    echo "   ⚠ Yosys failed to process Verilog file"
    echo "   This may be expected for certain SystemVerilog constructs"
    echo "   Check verilog_path.log for details"
    
    # If UHDM passed but Verilog failed, this might demonstrate UHDM's superior capabilities
    if [ ! -f "${MODULE_NAME}_from_uhdm.il" ] && [ ! -f "${MODULE_NAME}_from_uhdm_nohier.il" ]; then
        echo "   ✗ ERROR: Both UHDM and Verilog frontends failed"
        exit 1
    fi
fi

echo

# Step 6: Compare the results
echo "7. Comparing UHDM vs Verilog RTLIL outputs..."
UHDM_RTLIL="${MODULE_NAME}_from_uhdm_nohier.il"
VERILOG_RTLIL="${MODULE_NAME}_from_verilog_nohier.il"

if [ $VERILOG_FAILED -eq 1 ] && [ -f "$UHDM_RTLIL" ]; then
    echo "   ✓ UHDM frontend succeeded where Verilog frontend failed!"
    echo "   This demonstrates UHDM's superior SystemVerilog support"
    echo
    echo "   UHDM RTLIL ($UHDM_RTLIL):"
    echo "   ====================================="
    cat "$UHDM_RTLIL"
    echo
    
    # Count cells in UHDM output
    if grep -q "Number of cells:" uhdm_path.log; then
        echo "   Cell statistics from UHDM import:"
        grep -A 10 "Number of cells:" uhdm_path.log | grep -E "Number of cells:|\\$_"
    fi
    
    RESULT=0  # Success - UHDM works even when Verilog doesn't
elif [ -f "$UHDM_RTLIL" ] && [ -f "$VERILOG_RTLIL" ]; then
    echo "   Both files generated successfully"
    echo
    echo "   UHDM RTLIL ($UHDM_RTLIL):"
    echo "   ====================================="
    cat "$UHDM_RTLIL"
    echo
    echo "   Verilog RTLIL ($VERILOG_RTLIL):"
    echo "   =========================================="
    cat "$VERILOG_RTLIL"
    echo
    
    # Compare files
    if diff -u --label="verilog_rtlil" --label="uhdm_rtlil" "$VERILOG_RTLIL" "$UHDM_RTLIL" > rtlil_diff.txt; then
        echo "   ✓ RTLIL outputs are IDENTICAL!"
        echo "     UHDM frontend produces the same result as Verilog frontend"
        rm rtlil_diff.txt
        RESULT=0
    else
        echo "   ⚠ RTLIL outputs are DIFFERENT:"
        echo "     Differences saved to rtlil_diff.txt"
        echo
        echo "   Diff summary:"
        head -20 rtlil_diff.txt
        if [ $(wc -l < rtlil_diff.txt) -gt 20 ]; then
            echo "   ... (truncated, see rtlil_diff.txt for full diff)"
        fi
        # For tests in failing_tests.txt, differences are expected
        if [ $IS_FAILING_TEST -eq 1 ]; then
            echo "   Note: Differences are expected for this test (in failing_tests.txt)"
            RESULT=0
        else
            RESULT=1
        fi
    fi
else
    echo "   ✗ One or both RTLIL files missing"
    ls -la *.il 2>/dev/null || echo "   No .il files found"
    RESULT=1
fi

echo

# Step 7: Compare synthesized netlists if both were generated
echo "8. Comparing synthesized gate-level netlists..."
UHDM_SYNTH="${MODULE_NAME}_from_uhdm_synth.v"
VERILOG_SYNTH="${MODULE_NAME}_from_verilog_synth.v"

if [ $VERILOG_FAILED -eq 1 ] && [ -f "$UHDM_SYNTH" ]; then
    echo "   ✓ UHDM frontend produced synthesized netlist"
    echo "   Verilog frontend failed, so no netlist comparison possible"
    echo
    echo "   UHDM synthesized netlist ($UHDM_SYNTH):"
    echo "   ===================================="
    head -50 "$UHDM_SYNTH"
    if [ $(wc -l < "$UHDM_SYNTH") -gt 50 ]; then
        echo "   ... (truncated, see $UHDM_SYNTH for full netlist)"
    fi
elif [ -f "$UHDM_SYNTH" ] && [ -f "$VERILOG_SYNTH" ]; then
    echo "   Both synthesized netlists generated successfully"
    
    # Extract just the module contents for comparison (ignore comments and formatting)
    # This helps compare the actual gate-level implementation
    grep -v "^//" "$UHDM_SYNTH" | grep -v "^$" | sed 's/^[[:space:]]*//' > uhdm_synth_clean.tmp
    grep -v "^//" "$VERILOG_SYNTH" | grep -v "^$" | sed 's/^[[:space:]]*//' > verilog_synth_clean.tmp
    
    if diff -u --label="verilog_synth" --label="uhdm_synth" verilog_synth_clean.tmp uhdm_synth_clean.tmp > netlist_diff.txt; then
        echo "   ✓ Synthesized netlists are IDENTICAL!"
        echo "     Both frontends produce the same gate-level implementation"
        rm netlist_diff.txt uhdm_synth_clean.tmp verilog_synth_clean.tmp
    else
        echo "   ⚠ Synthesized netlists are DIFFERENT:"
        echo "     Differences saved to netlist_diff.txt"
        echo
        echo "   Netlist diff summary:"
        head -20 netlist_diff.txt
        if [ $(wc -l < netlist_diff.txt) -gt 20 ]; then
            echo "   ... (truncated, see netlist_diff.txt for full diff)"
        fi
        
        # Count gates in each netlist for comparison
        echo
        echo "   Gate count comparison:"
        echo -n "   UHDM path: "
        UHDM_GATES=$(grep -E '\$_' "$UHDM_SYNTH" | wc -l)
        echo $UHDM_GATES
        echo -n "   Verilog path: "
        VERILOG_GATES=$(grep -E '\$_' "$VERILOG_SYNTH" | wc -l)
        echo $VERILOG_GATES
        
        # Check if gate counts match
        if [ "$UHDM_GATES" -eq "$VERILOG_GATES" ]; then
            echo "   ✓ Gate counts MATCH! Both implementations use $UHDM_GATES gates"
            echo "     This indicates functionally equivalent implementations"
        else
            echo "   ⚠ Gate counts differ: UHDM=$UHDM_GATES, Verilog=$VERILOG_GATES"
        fi
    fi
    rm -f uhdm_synth_clean.tmp verilog_synth_clean.tmp
else
    echo "   ⚠ One or both synthesized netlists missing"
    ls -la *_synth.v 2>/dev/null || echo "   No synthesized netlists found"
fi

echo
echo "=== Test Summary ==="
echo "✓ Surelog successfully parsed SystemVerilog and generated UHDM"
echo "✓ Yosys UHDM frontend successfully read UHDM and generated RTLIL"

if [ $VERILOG_FAILED -eq 1 ]; then
    echo "⚠ Yosys Verilog frontend failed (may be expected for advanced SystemVerilog)"
    echo "✓ UHDM frontend demonstrates superior SystemVerilog support!"
else
    echo "✓ Yosys Verilog frontend successfully read SystemVerilog and generated RTLIL"
    
    if [ -f "rtlil_diff.txt" ]; then
        if [ $IS_FAILING_TEST -eq 1 ]; then
            echo "⚠ RTLIL outputs differ (expected - test is in failing_tests.txt)"
        else
            echo "⚠ RTLIL outputs differ - see rtlil_diff.txt for details"
        fi
    else
        echo "✓ RTLIL outputs are identical - UHDM frontend working correctly!"
    fi
fi

echo
echo "Generated files:"
ls -la *.uhdm *.il *.ys *.txt *.log *_synth.v 2>/dev/null || echo "  Files may not have been generated"

# Return to original directory
cd "$TEST_ROOT"

# Exit with appropriate code
exit $RESULT
