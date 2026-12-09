#!/bin/bash
# Build ghdl_ref.v, the GHDL-synthesized REFERENCE netlist of a test's VHDL,
# from the `# ghdl: <module> <ghdl --synth args...>` lines of its project.f.
#
# read_verilog, read_slang and Verilator cannot read VHDL, so a VHDL test has
# no oracle among the usual ones.  GHDL elaborates VHDL on its own (nothing
# shared with Surelog's VHDL builder) and `ghdl --synth --out=verilog` writes
# the result as plain Verilog, which yosys (the test_structural.ys miter) and
# Verilator (the co-sim, via `# simref: ghdl_ref.v ...`) both read.
#
# Each line synthesizes one entity and renames the netlist's top module to
# <module>, so one entity can appear once per generic set:
#   # ghdl: vreg_w8 -gW=8 pkg.vhd vreg.vhd -e vreg
#
# Run from the test directory.  GHDL is $GHDL, else `ghdl` on PATH, else the
# local install under /usr/local/bin/HDL_simulator.
set -e
GHDL="${GHDL:-$(command -v ghdl || true)}"
[ -z "$GHDL" ] && [ -x /usr/local/bin/HDL_simulator/GHDL/bin/ghdl ] && \
    GHDL=/usr/local/bin/HDL_simulator/GHDL/bin/ghdl
if [ -z "$GHDL" ]; then
    echo "ghdl_ref.sh: GHDL not found (set \$GHDL or install ghdl)" >&2
    exit 1
fi
[ -f project.f ] || { echo "ghdl_ref.sh: no project.f" >&2; exit 1; }
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
out=ghdl_ref.v
: > "$out.tmp"
n=0
while IFS= read -r line; do
    [[ "$line" =~ ^[[:space:]]*#[[:space:]]*ghdl:[[:space:]]*([A-Za-z_][A-Za-z0-9_]*)[[:space:]]+(.*)$ ]] || continue
    name="${BASH_REMATCH[1]}"
    # shellcheck disable=SC2086
    "$GHDL" --synth --std=08 --workdir="$work" --out=verilog ${BASH_REMATCH[2]} > "$work/one.v"
    # GHDL emits the elaborated top LAST, after any sub-entity modules.
    top=$(grep -E '^module ' "$work/one.v" | tail -1 | awk '{print $2}')
    sed -E "s/^module ${top}\$/module ${name}/; s/^module ${top}([^A-Za-z0-9_])/module ${name}\1/" \
        "$work/one.v" >> "$out.tmp"
    rm -f "$work"/*.cf
    n=$((n + 1))
done < project.f
[ "$n" -gt 0 ] || { echo "ghdl_ref.sh: no '# ghdl:' line in project.f" >&2; exit 1; }
mv "$out.tmp" "$out"
echo "ghdl_ref.sh: $n entit$([ $n -eq 1 ] && echo y || echo ies) -> $out ($("$GHDL" --version | head -1))"
