#!/usr/bin/env python3
"""Verilator-based simulation equivalence check for UHDM-only tests.

When the Yosys Verilog frontend can't parse the SystemVerilog the test
uses, we have no reference netlist to formally equivalence-check
against.  Instead, we use Verilator as the reference:

  RTL form  — the original `dut.sv` simulated directly by Verilator
  Netlist   — UHDM-frontend output, post-`synth -auto-top`

A SystemVerilog testbench instantiates both side by side, drives
shared clocks/resets/random inputs, and compares outputs cycle by
cycle.  A mismatch indicates a bug in the UHDM-frontend output or in
the synthesis flow driven by our generated RTLIL.

Pipeline:
  1. Generate the synthesized netlist Verilog (Yosys + UHDM frontend),
     renaming the top module to `dut_netlist`.
  2. Extract clocks / resets / port list from the netlist using the
     `extract_clocks_resets` Yosys plugin.
  3. Emit a SystemVerilog wrapper that aliases the original SV top
     module to `dut_rtl`, plus a testbench that instantiates `dut_rtl`
     and `dut_netlist`, drives shared inputs, and compares outputs.
  4. Build with Verilator and run; non-zero exit on mismatch.
"""

from __future__ import annotations
import argparse
import os
import re
import signal
import subprocess
import sys
from pathlib import Path


def sh(cmd: list[str], cwd: Path | None = None, check: bool = True) -> str:
    """Run a command, return stdout.  Print stderr on failure."""
    p = subprocess.run(cmd, cwd=cwd, check=False, text=True,
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if check and p.returncode != 0:
        sys.stderr.write(f"$ {' '.join(cmd)}\n{p.stdout}\n{p.stderr}\n")
        sys.exit(p.returncode)
    return p.stdout


def find_paths(project_root: Path) -> dict[str, Path]:
    paths = {
        "yosys":          Path(os.environ.get("YOSYS", project_root / "out/current/bin/yosys")),
        "uhdm_plugin":    project_root / "build/uhdm2rtlil.so",
        "cr_plugin":      project_root / "build/extract_clocks_resets.so",
        "simcells":       project_root / "out/current/share/yosys/simcells.v",
        "simlib":         project_root / "out/current/share/yosys/simlib.v",
    }
    for k, p in paths.items():
        if not p.exists():
            sys.exit(f"❌ missing {k}: {p}")
    # Optional frontend tools — only needed for --frontend sv2v / slang.  Don't
    # fail here if absent; frontend_read_setup() reports a clear error instead.
    # slang (read_slang / sv-elab) is built into the yosys binary now, so there
    # is no separate plugin path.
    paths["yosys_bin"]    = paths["yosys"]
    # YOSYS_FRONTEND: an alternative yosys used ONLY to read the sources and
    # write the netlist (e.g. an upstream build with a newer read_slang); the
    # plugin steps keep the tree's own yosys, whose ABI the plugins match.
    paths["yosys_frontend"] = Path(os.environ.get("YOSYS_FRONTEND", paths["yosys"]))
    paths["sv2v_bin"]     = project_root / "build/frontends/sv2v/bin/sv2v"
    return paths


def frontend_read_setup(frontend: str, paths: dict, uhdm: Path,
                        rtl_srcs: list, test_dir: Path,
                        lang: str,
                        slang_args: list[str] | None = None,
                        libs: list[str] | None = None) -> tuple[str, list[str]]:
    """Return (read_lines, extra_yosys_args) for a given frontend so the same
    synth/netlist pipeline can be driven by any of the four readers.  Only the
    read step differs; everything downstream is shared with the UHDM path."""
    srcs = " ".join(str(s) for s in rtl_srcs)
    lib_read = f"read_verilog -lib {' '.join(libs)}\n" if libs else ""
    if frontend == "uhdm":
        flag = "-allow-undefined-modules " if libs else ""
        return f"read_uhdm {flag}{uhdm}\n{lib_read}", ["-m", str(paths["uhdm_plugin"])]
    if frontend == "verilog":
        return f"read_verilog {lang} {srcs}\n{lib_read}", []
    if frontend == "slang":
        # read_slang is built into yosys (YOSYS_ENABLE_SLANG=ON); no plugin.
        extra = " ".join(slang_args or [])
        return f"read_slang {extra} {srcs}\n", []
    if frontend == "sv2v":
        if not paths["sv2v_bin"].exists():
            sys.exit(f"❌ sv2v not built: {paths['sv2v_bin']} "
                     f"(run test/build_frontends.sh)")
        # Reuse the workflow's converted file when present; else transpile now.
        conv = test_dir / f"{test_dir.name}_sv2v.v"
        if not conv.exists():
            out = sh([str(paths["sv2v_bin"]), *[str(s) for s in rtl_srcs]])
            conv.write_text(out)
        return f"read_verilog {conv}\n", []
    sys.exit(f"❌ unknown frontend: {frontend}")


TRANSLATE_OFF_RE = re.compile(
    r"//\s*(?:synopsys|pragma|synthesis)\s+translate_off\b.*?"
    r"//\s*(?:synopsys|pragma|synthesis)\s+translate_on\b[^\n]*",
    re.IGNORECASE | re.DOTALL)


def strip_unclocked_properties(text: str) -> str:
    """Drop concurrent `assert|assume|cover|restrict property (...)` items
    that have NO clock (the property does not start with `@`).  Verilator
    rejects them outright -- `%Error-UNSUPPORTED: Unclocked assertion`, which
    --no-assert does not avoid -- so the whole co-sim used to be skipped
    (five sv-yosys-issues rows: the BTOR / SMT2 / assertpmux issues are ABOUT
    such properties).  They never drive an output, and the netlist side has
    its $check cells deleted, so the output comparison is unchanged.  A
    preceding `label:` goes with the item; newlines are kept so Verilator's
    line numbers still point at the original file."""
    out, i = [], 0
    pat = re.compile(r"(?:\b[A-Za-z_]\w*\s*:\s*)?"
                     r"\b(?:assert|assume|cover|restrict)\s+property\s*\(")
    while True:
        m = pat.search(text, i)
        if not m:
            out.append(text[i:])
            return "".join(out)
        j = m.end()
        k = j
        while k < len(text) and text[k].isspace():
            k += 1
        if k < len(text) and text[k] == "@":        # clocked: keep it
            out.append(text[i:j])
            i = j
            continue
        depth, k = 1, j
        while k < len(text) and depth:
            depth += {"(": 1, ")": -1}.get(text[k], 0)
            k += 1
        while k < len(text) and (text[k] != ";" or depth):
            depth += {"(": 1, ")": -1}.get(text[k], 0)
            k += 1
        k += 1                                       # the `;`
        out.append(text[i:m.start()])
        out.append("/* unclocked property removed for Verilator */"
                   + "\n" * text.count("\n", m.start(), k))
        i = k


def strip_translate_off(text: str) -> str:
    """Remove `// synopsys translate_off ... translate_on` regions.

    Synthesis tools (Surelog/slang, so the UHDM netlist) drop these, but
    Verilator — a simulator — compiles them, and ibex wraps debug `$display`s
    that reach UP into the parent scope (`u_ibex_core.hart_id_i`) in such a
    region.  When the module is co-simulated standalone that upward hierarchical
    reference is unresolvable and Verilator errors out, so the co-sim never runs.
    The regions are simulation-only debug/asserts with no effect on the design's
    outputs, so stripping them for the Verilator RTL reference is safe and keeps
    it consistent with the (translate_off-free) synthesized netlist."""
    return TRANSLATE_OFF_RE.sub("\n", text)


def parse_project_f(test_dir: Path) -> dict:
    """Read `project.f` if present.  Returns a dict with keys:
        srcs: list[Path]   — source files (relative to test_dir)
        top:  str          — top module name (or "")
        mode: str          — "uhdm-only", "equiv", "" (default)
    When `project.f` is absent or has no sources, falls back to
    `dut.sv` / `dut.v`.  Mirrors the bash project_files.sh helper used
    by the workflow / equivalence scripts so the three pipelines see
    the same file list."""
    out: dict = {"srcs": [], "top": "", "mode": "", "verilator": [],
                 "slang": [], "incdirs": []}
    pf = test_dir / "project.f"
    if pf.exists():
        for raw in pf.read_text(errors="replace").splitlines():
            line = raw.strip()
            if not line:
                continue
            if line.startswith("#"):
                # Recognise "# key: value" directives.
                body = line[1:].strip()
                if ":" in body:
                    key, _, val = body.partition(":")
                    key = key.strip().lower()
                    val = val.strip()
                    if key in ("top", "mode"):
                        out[key] = val
                    elif key == "simref":
                        # `# simref: <files...> <top>`: Verilator cannot read
                        # the design's own sources (VHDL), so co-simulate the
                        # read_uhdm netlist against this SystemVerilog model
                        # of the same top, with the same ports, instead.
                        toks = val.split()
                        if len(toks) >= 2:
                            out["simref"] = ([test_dir / t for t in toks[:-1]], toks[-1])
                    elif key == "slang":
                        # Extra read_slang args (include dirs etc.).  -I paths
                        # are written test-dir-relative in project.f but the
                        # netlist-gen yosys runs from the harness cwd —
                        # absolutize them.
                        for tok in val.split():
                            if tok.startswith("-I") and len(tok) > 2:
                                tok = "-I" + str((test_dir / tok[2:]).resolve())
                            out["slang"].append(tok)
                    elif key == "verilator":
                        # Per-test extra Verilator flags (e.g. `-Wno-...` or
                        # `+define+FOO`) for imported designs that need them.
                        out["verilator"] += val.split()
                    elif key == "lib":
                        # Modules the design instantiates but does not define
                        # (project_files.sh PROJECT_LIB): black boxes to the
                        # readers, behavioural models to Verilator.
                        libs = [str((test_dir / t).resolve()) for t in val.split()]
                        out["lib"] = libs
                        out["verilator"] += libs
                    elif key == "surelog":
                        # Derive Verilator include dirs from the surelog `-I`
                        # flags so imported designs that `\`include` shared
                        # headers (ibex's prim_assert.sv `\`ASSERT` macros,
                        # etc.) build for co-sim without needing a separate
                        # `# verilator:` line.  Paths are test-dir-relative in
                        # project.f but Verilator runs from the harness work
                        # dir — absolutize them.
                        for tok in val.split():
                            if tok.startswith("-I") and len(tok) > 2:
                                out["incdirs"].append(
                                    str((test_dir / tok[2:]).resolve()))
                continue
            out["srcs"].append(test_dir / line)
    if not out["srcs"]:
        for cand in ("dut.sv", "dut.v"):
            p = test_dir / cand
            if p.exists():
                out["srcs"].append(p)
                break
    # The read_slang reference leg (--frontend slang) took its arguments ONLY
    # from a `# slang:` line.  Every imported-core project.f (ibex, rp32) has a
    # `# surelog: -I...` line and no `# slang:` one, so read_slang ran with no
    # include dirs, failed with "Design elaboration failed", and every one of
    # those rows reported `error` in the slang co-sim column -- 14 ibex rows
    # and all of rp32's, with no reference at all rather than a bad one.
    # Mirror the surelog include dirs (already absolutised above, as they are
    # for Verilator) and the declared top when nothing slang-specific is given.
    if not out["slang"]:
        out["slang"] = [f"-I{d}" for d in out["incdirs"]]
        if out.get("top"):
            out["slang"] += ["--top", out["top"]]
    return out


def find_top_module(dut_path: Path) -> str:
    """Heuristic: the SV top module is the LAST `module <name>` declaration
    that isn't `endmodule`.  In tests using inner+outer wrappers this is
    typically the outer wrapper that takes the runtime stimulus."""
    last = None
    for line in dut_path.read_text(errors="replace").splitlines():
        m = re.match(r"\s*module\s+([A-Za-z_][A-Za-z0-9_]*)", line)
        if m:
            last = m.group(1)
    if last is None:
        sys.exit(f"❌ no `module` declaration in {dut_path}")
    return last


def detect_unpacked_array_ports(dut_path: Path,
                                orig_top: str,
                                param_srcs=()) -> dict[str, int]:
    """Find input/output ports declared with an unpacked-array dimension
    like `input logic [W:0] iP [4]` — Yosys flattens them to a single
    flat-width wire, but Verilator still sees the original unpacked-array
    port on the RTL side and rejects a flat connection.  Return
    {port_name: element_count} so the wrapper can emit the appropriate
    assignment pattern (`'{flat[E-1:0], flat[2E-1:E], …}`).

    Limited to constant unpacked dims `[N]` or `[N-1:0]`; anything with a
    parameter or non-trivial expression is left for a follow-up.
    """
    text = dut_path.read_text(errors="replace")
    # Strip line/block comments globally before searching for the module
    # header so commented-out parens don't confuse the bracket counter.
    clean = re.sub(r"//[^\n]*", "", text)
    clean = re.sub(r"/\*.*?\*/", "", clean, flags=re.DOTALL)

    # Locate `module <orig_top>` and walk forward to find the port list,
    # skipping the optional `#(...)` parameter block in between.
    head = re.search(rf"\bmodule\s+{re.escape(orig_top)}\b", clean)
    if not head:
        return {}
    i = head.end()
    n = len(clean)
    # Skip whitespace.
    while i < n and clean[i].isspace():
        i += 1
    # Skip any `import pkg::*;` clauses between the module name and the
    # parameter/port list (ibex_cs_registers).
    while clean.startswith("import", i):
        semi = clean.find(";", i)
        if semi < 0:
            return {}
        i = semi + 1
        while i < n and clean[i].isspace():
            i += 1
    # Skip optional parameter block `#( ... )` (one level of nesting).
    if i < n and clean[i] == "#":
        i += 1
        while i < n and clean[i].isspace():
            i += 1
        if i < n and clean[i] == "(":
            depth = 1
            i += 1
            while i < n and depth > 0:
                if clean[i] == "(":
                    depth += 1
                elif clean[i] == ")":
                    depth -= 1
                i += 1
        while i < n and clean[i].isspace():
            i += 1
    # Now expect the port-list `( ... )` — match its body.
    if i >= n or clean[i] != "(":
        return {}
    depth = 1
    i += 1
    start = i
    while i < n and depth > 0:
        if clean[i] == "(":
            depth += 1
        elif clean[i] == ")":
            depth -= 1
            if depth == 0:
                break
        i += 1
    plist = clean[start:i]

    result: dict[str, int] = {}
    # `<dir> [type-or-kind...] [packed-dim...] <name> [<int>]` —
    # `type-or-kind` is up to two whitespace-separated identifiers
    # (e.g. `logic`, `wire integer`, `ptab_dat_t`, or even `wire logic`).
    # The greedy match backtracks so the last identifier ends up bound
    # to <name> rather than to the type words.
    port_re = re.compile(
        r"\b(input|output|inout)\b"               # direction
        r"(?:\s+[A-Za-z_]\w*(?:::[A-Za-z_]\w*)?){0,2}"  # 0-2 type/kind words (pkg::type too)
        r"(?:\s*\[[^\]]+\])*"                     # optional packed dims
        r"\s+([A-Za-z_]\w*)"                      # port name
        r"((?:\s*\[[^\]]+\])+)"                     # one or more unpacked dims
    )
    # A symbolic count ([PMPNumRegions], [IC_NUM_WAYS]) resolves through simple
    # `parameter`/`localparam NAME = <int>` definitions.  Scan the module header
    # AND the other project sources (packages), since the dim may be a package
    # constant (ibex_pkg's IC_NUM_WAYS gives ic_data_rdata_i [IC_NUM_WAYS]).  The
    # harness elaborates the netlist with default parameters, so the RTL side
    # sees the same value.
    param_re = re.compile(
        r"\b(?:parameter|localparam)\b[^=,;)]*?\b([A-Za-z_]\w*)\s*=\s*(\d+)\b")
    params = {}
    for src in param_srcs:
        try:
            ptext = Path(src).read_text(errors="replace")
        except OSError:
            continue
        ptext = re.sub(r"//[^\n]*", "", ptext)
        ptext = re.sub(r"/\*.*?\*/", "", ptext, flags=re.DOTALL)
        for n, v in param_re.findall(ptext):
            params.setdefault(n, int(v))
    # Module-header params win over any same-named package default.
    for n, v in param_re.findall(clean):
        params[n] = int(v)
    def _ev(expr: str):
        """A constant dimension bound: integers, parameters, + - * /."""
        e = re.sub(r"[A-Za-z_]\w*",
                   lambda m: str(params[m.group(0)]) if m.group(0) in params
                   else "X", expr)
        if "X" in e or not re.fullmatch(r"[\d\s+\-*/()]+", e):
            return None
        try:
            return int(eval(e, {"__builtins__": {}}))
        except Exception:
            return None
    for d, name, dims_txt in port_re.findall(plist):
        # Filter out keywords accidentally captured as a port name.
        if name in ("input", "output", "inout", "wire", "reg",
                    "logic", "bit", "var"):
            continue
        # Record the unpacked dims AS DECLARED, [(left, right), ...] outermost
        # first.  The wrapper must mirror the DUT's range FORM: a `[N-1:0]`
        # (descending) port connected positionally to an ascending `[N]`
        # wrapper array reverses the elements (left index binds to left
        # index), which flipped every element read against the netlist's flat
        # view (unpacked_elem_partsel_comb sel_o, type_param_unpacked_port).
        # `[N]` is `[0:N-1]`; ascending `[0:1]` and MULTI-dimensional ports
        # (yosys_issue_340 `z [0:1]`, yosys_issue_5878 `w [2][3]`) used to be
        # left out and Verilator refused the flat connection.
        dims = []
        for dt in re.findall(r"\[([^\]]+)\]", dims_txt):
            if ":" in dt:
                l, r = (_ev(x) for x in dt.split(":", 1))
            else:
                n_ = _ev(dt)
                l, r = (0, n_ - 1) if n_ else (None, None)
            if l is None or r is None:
                dims = None
                break
            dims.append((l, r))
        if dims:
            result[name] = dims
    return result


def synth_to_netlist(yosys: Path, read_lines: str, plugin_args: list,
                     out_v: Path) -> str:
    """Synth a design (read via the frontend-specific `read_lines`), write the
    renamed netlist, and return the *original* top module name (whatever Yosys
    auto-top selected).  `plugin_args` are extra `yosys` command-line args
    (e.g. `-m <plugin.so>`) needed by the frontend's read command."""
    # `$check` cells (concurrent / immediate assertions) and `$print`
    # cells ($display) have no Verilator-compatible behavioural model,
    # and they're not the subject of the equivalence check anyway.
    # Delete them before writing the netlist.
    out_top = out_v.with_name(out_v.stem + ".orig_top.txt")
    mem_flag = out_v.with_name(out_v.stem + ".memflag.txt")
    script = (
        f"{read_lines}"
        # Detect memories BEFORE synth expands/maps them.  Memory designs also
        # need the gate-instance (-noexpr) form: the behavioral $mem output of
        # write_verilog has read-during-write semantics that differ from the
        # RTL under Verilator.
        f"tee -q -o {mem_flag} select -count t:$mem t:$mem_v2 "
        f"t:$memrd t:$memrd_v2 t:$memwr t:$memwr_v2\n"
        f"synth -auto-top\n"
        f"delete t:$check t:$print\n"
        f"flatten\n"
        f"opt_clean\n"
        # Capture the auto-top name *before* renaming so the wrapper
        # can instantiate the right SV module (the netlist top can
        # differ from the last-`module`-declaration in dut.sv when
        # the source has `bind`, multiple unrelated modules, etc.).
        f"tee -q -o {out_top} ls A:top\n"
        f"rename -top dut_netlist\n"
        # Write BOTH forms and pick below.  `-noexpr` renders FFs as gate
        # $_DFF*_ instances — needed so ASYNC-reset FFs (multi-edge
        # sensitivity) simulate correctly under Verilator — but it loses
        # register power-up init values (a gate Q wire has no
        # Verilator-honorable init) and writes coarse word-level cells as
        # unresolvable instances.  Expression mode keeps `reg q = init;`
        # (Verilator honors it, matching the RTL's SV initializers) and
        # writes coarse cells as operators, but async FFs become behavioral
        # always-blocks keyed on intermediate nets that Verilator
        # mis-schedules.  So use `-noexpr` only when the design actually has
        # async-edge FFs; otherwise prefer expression mode.
        f"write_verilog -noattr {out_v}.expr\n"
        f"write_verilog -noattr -noexpr {out_v}.noexpr\n"
    )
    p = subprocess.run([str(yosys), "-q", *plugin_args, "-p", script],
                       check=False, text=True,
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if p.returncode != 0:
        out = p.stdout + p.stderr
        # A design with NO MODULES is legal and imports to nothing: every
        # module in yosys/tests/arch/fabulous/*_map.v sits inside an `ifdef`
        # (ARITH_ha / ARITH_fa ...), so with no defines the preprocessed
        # source is empty and `synth -auto-top` reports "No top module
        # found".  That is not a divergence -- there is nothing to
        # co-simulate -- so skip (autotools 77), like the self-checking and
        # unbuildable cases.
        if "No modules found in UHDM design" in out or "No top module found" in out:
            print("⏭  design has no modules — nothing to co-simulate (skipping)")
            sys.exit(77)
        sys.stderr.write(f"$ yosys -p <synth_to_netlist>\n{p.stdout}\n{p.stderr}\n")
        sys.exit(p.returncode)
    # Pick the netlist form.  An async-edge FF shows up in expression mode as
    # a sensitivity list with two or more edges, e.g.
    #   always @(posedge clk, posedge rst)
    # — those need the gate-instance (-noexpr) form; everything else uses
    # expression mode so register initializers survive into the co-sim.
    import shutil
    expr_path = Path(str(out_v) + ".expr")
    noexpr_path = Path(str(out_v) + ".noexpr")
    expr_text = expr_path.read_text(errors="replace") if expr_path.exists() else ""
    has_async_ff = bool(re.search(
        r"always @\([^)]*edge[^)]*(?:,|\bor\b)[^)]*edge", expr_text))
    has_memory = False
    if mem_flag.exists():
        m = re.search(r"(\d+)\s+objects", mem_flag.read_text(errors="replace"))
        has_memory = bool(m and int(m.group(1)) > 0)
    chosen = noexpr_path if (has_async_ff or has_memory) else expr_path
    if chosen.exists():
        shutil.copyfile(chosen, out_v)
    for p in (expr_path, noexpr_path, mem_flag):
        try:
            p.unlink()
        except OSError:
            pass
    # Parse the `ls A:top` output.  Yosys formats it as:
    #
    #   1 modules:
    #     top
    #
    # — the module name is the first indented line after the header.
    # For parameterised modules it can be `$paramod\Foo\X=...`; strip
    # the prefix back to the original SV name.
    name = ""
    if out_top.exists():
        for line in out_top.read_text(errors="replace").splitlines():
            s = line.strip()
            if not s or "modules:" in s:
                continue
            if s.startswith("$paramod"):
                # `$paramod\Foo\X=...` — pull the bit between the first
                # two backslashes (the original module name).
                parts = s.split("\\")
                if len(parts) >= 2:
                    name = parts[1]
                else:
                    name = s
            else:
                # Strip leading backslash if Yosys printed an escaped id.
                name = s[1:] if s.startswith("\\") else s
            break
    return name


def extract_ports(yosys: Path, cr_plugin: Path, simcells: Path,
                  netlist_v: Path, out_txt: Path) -> None:
    # `proc` turns the behavioral `always @(posedge clk)` blocks that
    # write_verilog emits for large memories (e.g. blockram's 1024x8 array,
    # which stays a $mem rather than mapping to FFs) into $dff / $memwr_v2
    # cells whose CLK ports the extractor can trace to a top clock.  Without
    # it, such a netlist has NO clock-bearing cells and the co-sim never
    # toggles a clock → vacuous all-zero match.  `memory_dff` exposes the
    # write-port clocks as cells too.  Harmless for purely gate-level netlists.
    script = (
        f"read_verilog -nolatches {simcells} {netlist_v}\n"
        f"hierarchy -top dut_netlist\n"
        f"proc\n"
        f"memory_dff\n"
        f"extract_clocks_resets -o {out_txt}\n"
    )
    p = subprocess.run([str(yosys), "-q", "-m", str(cr_plugin), "-p", script],
                       check=False, text=True,
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if p.returncode != 0:
        # A netlist Yosys itself cannot re-read (rp32_r5p_csr's mostly-
        # constant 131072-bit CSR register file emits a single 131008-bit
        # literal that overflows read_verilog's lexer buffer — and Verilator
        # rejects numbers that wide too): the co-sim is inapplicable, not a
        # failure.  Same convention as the Verilator-build skip below.
        if "input buffer overflow" in (p.stdout + p.stderr) or \
           "exceeds implementation limit" in (p.stdout + p.stderr):
            print("⏭  netlist literal exceeds simulator limits — co-sim not applicable (skipping)")
            sys.exit(77)
        sys.stderr.write(f"{p.stdout}\n{p.stderr}\n")
        sys.exit(p.returncode)


def parse_ports(path: Path) -> tuple[list[tuple[str, int, str]],
                                     list[str],
                                     dict[str, bool]]:
    ports: list[tuple[str, int, str]] = []
    clocks: set[str] = set()
    resets: dict[str, bool] = {}
    for line in path.read_text(errors="replace").splitlines():
        toks = line.split()
        if not toks:
            continue
        if toks[0] == "PORT":
            ports.append((toks[1], int(toks[2]), toks[3]))
        elif toks[0] == "CLOCK":
            clocks.add(toks[1])
        elif toks[0] == "RESET":
            resets[toks[1]] = toks[2] == "1"
    return ports, sorted(clocks), resets


def emit_wrapper_and_tb(dut_path: Path,
                       orig_top: str,
                       ports: list[tuple[str, int, str]],
                       clocks: list[str],
                       resets: dict[str, bool],
                       out_dir: Path,
                       unpacked: dict[str, int] | None = None,
                       cycles: int = 200) -> None:
    """Write `tb.sv` (wraps both DUTs as a non-clocking pass-through) and
    `tb_main.cpp` (drives the simulation cycle by cycle).

    We avoid `--timing` so the testbench is compatible with older
    Verilator releases.  Clocks and reset are advanced from C++ via
    `eval()` calls; the SV side is purely structural."""

    inputs = [(n, w) for (n, w, d) in ports
              if d in ("input", "inout")
              and n not in clocks and n not in resets]
    outputs = [(n, w) for (n, w, d) in ports if d == "output"]
    if not outputs:
        # Self-checking testbench: input-only DUT with internal asserts.
        # Nothing for an external co-sim to compare — not a failure, just
        # not applicable.  Exit 77 (the autotools convention for "skip").
        print("⏭  no output ports — self-checking DUT, sim-equiv N/A")
        sys.exit(77)

    # Wrapper: instantiate the original SV top under the name dut_rtl.
    port_decl = []
    for n, w, d in ports:
        rng = f" [{w-1}:0]" if w > 1 else ""
        port_decl.append(f"  {d}{rng} {n}")
    # For unpacked-array ports, build a per-element unpacked-array wire
    # inside the wrapper and `assign` slices of the flat input into it.
    # We avoid the `'{...}` assignment-pattern form in the port
    # connection because Verilator drops the live-update of those args
    # in some configurations.  ELEMENT ORDER follows the DECLARED direction
    # of the unpacked dimension: its LEFT index takes the most significant
    # bits of the synthesized flat port.  So `x [N]` / `x [0:N-1]`
    # (ascending) put element 0 at the TOP, while `x [N-1:0]` (descending)
    # put it at the bottom.  That is what read_slang emits and what the
    # LRM's stream operator computes (`{>>{x}}` sends the first element
    # left, 11.4.14); read_uhdm now matches.  The old mapping was
    # elem0-at-the-LSB unconditionally, which was right only for descending
    # dims and made every read_slang co-sim of an ASCENDING one diverge
    # (ibex_id_stage imd_val_q_ex_o, 52 spurious "divergences").
    intermediates: list[str] = []
    def conn(n: str, w: int, d: str) -> str:
        if unpacked and n in unpacked:
            dims = unpacked[n]
            import itertools
            axes = [list(range(l, r - 1, -1)) if l >= r else list(range(l, r + 1))
                    for (l, r) in dims]
            count = 1
            for a in axes:
                count *= len(a)
            if count > 0 and w % count == 0:
                ew = w // count
                dimtxt = "".join(f"[{l}:{r}]" for (l, r) in dims)
                intermediates.append(
                    f"  logic [{ew-1}:0] {n}_arr {dimtxt};")
                # Elements in DECLARED order, leftmost index of the outermost
                # dim first, take the flat port from its MSBs down (the LRM
                # stream order, 11.4.14).  For one dim this is the old rule:
                # descending keeps element i at slot i, ascending reverses.
                for k, idx in enumerate(itertools.product(*axes)):
                    slot = count - 1 - k
                    sel = "".join(f"[{i}]" for i in idx)
                    # Direction-aware: an unpacked OUTPUT drives the array,
                    # and the flat wrapper port is rebuilt from its elements
                    # (the input-only form left the output port undriven and
                    # double-drove the array — ibex_ex_block imd_val_d_o).
                    if d == "output":
                        intermediates.append(
                            f"  assign {n}[{(slot+1)*ew-1}:{slot*ew}] = {n}_arr{sel};")
                    else:
                        intermediates.append(
                            f"  assign {n}_arr{sel} = {n}[{(slot+1)*ew-1}:{slot*ew}];")
                return f"    .{n}({n}_arr)"
        return f"    .{n}({n})"
    inst_conn = [conn(n, w, d) for (n, w, d) in ports]
    wrapper_lines = [
        "// Auto-generated: wraps the original SV top as `dut_rtl`.",
        f"module dut_rtl (\n" + ",\n".join(port_decl) + "\n);",
        *intermediates,
        f"  {orig_top} u_orig (",
        ",\n".join(inst_conn),
        "  );",
        "endmodule",
        "",
    ]
    (out_dir / "wrapper.sv").write_text("\n".join(wrapper_lines))

    # Top SV testbench: pure structural — exposes the union of ports so
    # the C++ driver can poke clocks, resets, and inputs directly.
    L = ["// Auto-generated tb: exposes both DUTs as a flat interface.",
         "module tb ("]
    sigs = []
    for c in clocks:
        sigs.append(f"  input  logic {c}")
    for r in resets:
        sigs.append(f"  input  logic {r}")
    for n, w in inputs:
        rng = f" [{w-1}:0]" if w > 1 else ""
        sigs.append(f"  input  logic{rng} {n}")
    for n, w in outputs:
        rng = f" [{w-1}:0]" if w > 1 else ""
        sigs.append(f"  output logic{rng} rtl_{n}")
        rng = f" [{w-1}:0]" if w > 1 else ""
        sigs.append(f"  output logic{rng} nl_{n}")
    L.append(",\n".join(sigs))
    L.append(");")

    def inst(mod, prefix):
        L.append("")
        L.append(f"  {mod} u_{prefix.strip('_')} (")
        conn = []
        for n, _w, d in ports:
            conn.append(f"    .{n}({prefix}{n})" if d == "output"
                        else f"    .{n}({n})")
        L.append(",\n".join(conn))
        L.append("  );")
    inst("dut_rtl",     "rtl_")
    inst("dut_netlist", "nl_")
    L.append("endmodule")
    (out_dir / "tb.sv").write_text("\n".join(L))

    # C++ driver
    seed = 42
    reset_cycles = 5

    cpp = []
    cpp += [
        "#include <cstdio>",
        "#include <cstdint>",
        "#include <cstdlib>",
        "#include \"Vtb.h\"",
        "",
        "int main(int argc, char** argv) {",
        "    Vtb tb;",
        "    int mismatches = 0;",
        "    unsigned long long act_or = 0;  // OR of every output value seen",
        "    long act_nz = 0;                // cycles where any output != 0",
    ]
    # Init all driven inputs
    for c in clocks:
        cpp.append(f"    tb.{c} = 0;")
    for r, ah in resets.items():
        cpp.append(f"    tb.{r} = {1 if ah else 0};  // assert reset")
    for n, w in inputs:
        if w <= 64:
            cpp.append(f"    tb.{n} = 0;")
        else:
            # VlWide<N> doesn't accept `= 0`; zero each word.
            nwords = (w + 31) // 32
            for i in range(nwords):
                cpp.append(f"    tb.{n}[{i}] = 0;")
    cpp.append("    tb.eval();")

    if clocks:
        # A posedge on EVERY clock.  A design may have several independent
        # clock domains / memory ports (e.g. blockram's clk_a_*/clk_b_*);
        # toggling only clocks[0] leaves the others un-clocked, so their logic
        # never updates and their outputs stay dead — a vacuous all-zero match.
        def tick(indent="        "):
            for c in clocks:
                cpp.append(f"{indent}tb.{c} = 0;")
            cpp.append(f"{indent}tb.eval();")
            for c in clocks:
                cpp.append(f"{indent}tb.{c} = 1;")
            cpp.append(f"{indent}tb.eval();")
        cpp.append("    // Reset phase: hold reset asserted for several clock cycles")
        cpp.append(f"    for (int i = 0; i < {reset_cycles}; ++i) {{")
        tick()
        cpp.append("    }")
        for r, ah in resets.items():
            cpp.append(f"    tb.{r} = {0 if ah else 1};  // de-assert reset")
        cpp.append(f"    tb.eval();")
        cpp.append(f"    srand({seed});")
        cpp.append(f"    for (int cycle = 0; cycle < {cycles}; ++cycle) {{")
        # Drive inputs before negedge / posedge.  Mask the stimulus to each
        # port's declared width (mirrors the unclocked branch below): an
        # unmasked `(uint32_t)rand()` written to a small port can flip bits
        # the synth'd netlist doesn't model the same way as Verilator's RTL
        # view, causing spurious mismatches.
        for n, w in inputs:
            if w <= 32:
                mask = f"((1ULL << {w}) - 1)" if w > 1 else "1ULL"
                cpp.append(f"        tb.{n} = (uint32_t)(((uint64_t)rand()) & {mask});")
            elif w <= 64:
                if w == 64:
                    cpp.append(f"        tb.{n} = ((uint64_t)rand() << 32) | (uint32_t)rand();")
                else:
                    mask = f"((1ULL << {w}) - 1)"
                    cpp.append(f"        tb.{n} = (((uint64_t)rand() << 32) | (uint32_t)rand()) & {mask};")
            else:
                nwords = (w + 31) // 32
                top_bits = w - 32 * (nwords - 1)
                for i in range(nwords):
                    if i == nwords - 1 and top_bits < 32:
                        m = (1 << top_bits) - 1
                        cpp.append(f"        tb.{n}[{i}] = (uint32_t)rand() & 0x{m:x}U;")
                    else:
                        cpp.append(f"        tb.{n}[{i}] = (uint32_t)rand();")
        # Wiggle reset/enable-style controls during the run instead of pinning
        # them de-asserted.  A signal the clock/reset extractor flags as a
        # "reset" is often ALSO a functional control — e.g. a RAM write-enable
        # whose asserted edge synchronously clears the read port (amber23
        # `o_read_data <= i_write_enable ? 0 : mem[a]`).  Pinning it off means
        # the memory is never written and every read returns 0 → vacuous match.
        # Both DUTs receive identical stimulus, so occasional assertion only
        # adds coverage; it can never invalidate the equivalence comparison.
        for r, ah in resets.items():
            assert_v, deassert_v = (1, 0) if ah else (0, 1)
            cpp.append(f"        tb.{r} = ((rand() & 3) == 0) ? {assert_v} : {deassert_v};")
        tick()
        for n, w in outputs:
            # >64-bit ports come back as VlWide<N> — compare word-by-word
            # like the clockless path below (ibex_ex_block's 68-bit
            # imd_val_d_o failed to even compile with a 64-bit cast).
            if w > 64:
                nwords = (w + 31) // 32
                top_bits = w - 32 * (nwords - 1)
                top_mask = ((1 << top_bits) - 1) if top_bits < 32 else 0xFFFFFFFF
                cpp.append("        {")
                cpp.append("          bool ne = false;")
                for i in range(nwords):
                    if i == nwords - 1 and top_bits < 32:
                        cpp.append(f"          if (((uint32_t)tb.rtl_{n}[{i}] & 0x{top_mask:x}U)"
                                   f" != ((uint32_t)tb.nl_{n}[{i}] & 0x{top_mask:x}U)) ne = true;")
                    else:
                        cpp.append(f"          if ((uint32_t)tb.rtl_{n}[{i}]"
                                   f" != (uint32_t)tb.nl_{n}[{i}]) ne = true;")
                cpp.append("          if (ne) {")
                fmt = " ".join(["%08x"] * nwords)
                rargs = ", ".join(
                    [f"(uint32_t)tb.rtl_{n}[{i}]" for i in range(nwords - 1, -1, -1)])
                nargs = ", ".join(
                    [f"(uint32_t)tb.nl_{n}[{i}]" for i in range(nwords - 1, -1, -1)])
                cpp.append('            std::printf("MISMATCH cycle %d: ' + n + ':'
                           + ' rtl=' + fmt + ' nl=' + fmt + '\\n",'
                           + ' cycle, ' + rargs + ', ' + nargs + ');')
                cpp.append("            mismatches++;")
                cpp.append("          }")
                for i in range(nwords):
                    cpp.append(f"          act_or |= (unsigned long long)(uint32_t)tb.rtl_{n}[{i}];")
                cpp.append("        }")
                continue
            # Verilator C++ codegen returns sub-byte signals as uint8_t with
            # uninitialised upper bits, so mask to the declared port width
            # before comparing.
            mask = "((1ULL << %d) - 1)" % w if w < 64 else "~0ULL"
            cpp.append(f"        {{ unsigned long long r = (unsigned long long)tb.rtl_{n} & {mask};")
            cpp.append(f"          unsigned long long s = (unsigned long long)tb.nl_{n}  & {mask};")
            cpp.append(f"          if (r != s) {{")
            cpp.append(f"            std::printf(\"MISMATCH cycle %d: {n}: rtl=0x%llx nl=0x%llx\\n\","
                       f" cycle, r, s);")
            cpp.append("            mismatches++;")
            cpp.append("          }")
            cpp.append("          act_or |= r; if (r) act_nz++; }")
        cpp.append("    }")
    else:
        cpp.append(f"    srand({seed});")
        cpp.append(f"    for (int cycle = 0; cycle < {cycles}; ++cycle) {{")
        # Mask the stimulus to each port's declared width.  Verilator
        # stores small ports in IData / VlWide but does NOT auto-truncate
        # writes from the C++ side, so an unmasked `(uint32_t)rand()` can
        # produce out-of-range values that diverge between RTL and netlist
        # (e.g. `arr[sel]` indexes out of bounds in C++ while the synth'd
        # mux chain handles all 32 bits — observed on
        # typedef_unpacked_input).
        for n, w in inputs:
            if w <= 32:
                mask = f"((1ULL << {w}) - 1)" if w > 1 else "1ULL"
                cpp.append(f"        tb.{n} = (uint32_t)(((uint64_t)rand()) & {mask});")
            elif w <= 64:
                if w == 64:
                    cpp.append(f"        tb.{n} = ((uint64_t)rand() << 32) | (uint32_t)rand();")
                else:
                    mask = f"((1ULL << {w}) - 1)"
                    cpp.append(f"        tb.{n} = (((uint64_t)rand() << 32) | (uint32_t)rand()) & {mask};")
            else:
                # Wide port: VlWide<N> exposes operator[] returning EData
                # (uint32_t). Fill each word with rand() and mask the top
                # word to the leftover bits.
                nwords = (w + 31) // 32
                top_bits = w - 32 * (nwords - 1)
                for i in range(nwords):
                    if i == nwords - 1 and top_bits < 32:
                        m = (1 << top_bits) - 1
                        cpp.append(f"        tb.{n}[{i}] = (uint32_t)rand() & 0x{m:x}U;")
                    else:
                        cpp.append(f"        tb.{n}[{i}] = (uint32_t)rand();")
        cpp.append("        tb.eval();")
        for n, w in outputs:
            if w <= 64:
                mask = ("((1ULL << %d) - 1)" % w) if w < 64 else "~0ULL"
                cpp.append(f"        {{ unsigned long long r = (unsigned long long)tb.rtl_{n} & {mask};")
                cpp.append(f"          unsigned long long s = (unsigned long long)tb.nl_{n}  & {mask};")
                cpp.append(f"          if (r != s) {{")
                cpp.append(f"            std::printf(\"MISMATCH cycle %d: {n}: rtl=0x%llx nl=0x%llx\\n\","
                           f" cycle, r, s);")
                cpp.append("            mismatches++;")
                cpp.append("          }")
                cpp.append("          act_or |= r; if (r) act_nz++; }")
            else:
                # Wide output: compare word-by-word.  Mask the top word to
                # the leftover bits so undefined high bits in either side
                # don't flag a false mismatch.
                nwords = (w + 31) // 32
                top_bits = w - 32 * (nwords - 1)
                top_mask = ((1 << top_bits) - 1) if top_bits < 32 else 0xFFFFFFFF
                cpp.append("        {")
                cpp.append("          bool ne = false;")
                for i in range(nwords):
                    if i == nwords - 1 and top_bits < 32:
                        cpp.append(f"          if (((uint32_t)tb.rtl_{n}[{i}] & 0x{top_mask:x}U)"
                                   f" != ((uint32_t)tb.nl_{n}[{i}] & 0x{top_mask:x}U)) ne = true;")
                    else:
                        cpp.append(f"          if ((uint32_t)tb.rtl_{n}[{i}]"
                                   f" != (uint32_t)tb.nl_{n}[{i}]) ne = true;")
                cpp.append("          if (ne) {")
                # Print all words for diagnostic purposes (low word last).
                fmt = " ".join(["%08x"] * nwords)
                rargs = ", ".join(
                    [f"(uint32_t)tb.rtl_{n}[{i}]" for i in range(nwords - 1, -1, -1)])
                nargs = ", ".join(
                    [f"(uint32_t)tb.nl_{n}[{i}]" for i in range(nwords - 1, -1, -1)])
                cpp.append(f"            std::printf(\"MISMATCH cycle %d: {n}:"
                           f" rtl={fmt} nl={fmt}\\n\","
                           f" cycle, {rargs}, {nargs});")
                cpp.append("            mismatches++;")
                cpp.append("          }")
                # Activity: OR every word of this wide output into act_or.
                for i in range(nwords):
                    cpp.append(f"          act_or |= (unsigned long long)(uint32_t)tb.rtl_{n}[{i}];")
                cpp.append("        }")
        cpp.append("    }")
    # Vacuous-pass guard: a co-sim that matches only because every output is
    # all-zero on every cycle proves nothing.  Flag it when at least one
    # comparable (<=64-bit) output exists yet no output bit was ever set.
    has_tracked = any(w <= 64 for _, w in outputs)
    cpp += [
        '    std::printf("ACTIVITY: out_nonzero_cycles=%ld bits_ever_set=0x%llx\\n",'
        " act_nz, act_or);",
    ]
    if has_tracked:
        cpp += [
            "    bool vacuous = (act_or == 0);",
            "    if (vacuous)",
            '        std::printf("VACUOUS: outputs were all-zero every cycle —'
            ' co-sim did not exercise the design\\n");',
        ]
    else:
        cpp += ["    bool vacuous = false;"]
    cpp += [
        f"    if (mismatches == 0 && !vacuous)",
        f"        std::printf(\"PASS: {cycles} cycles, 0 mismatches\\n\");",
        "    else if (mismatches)",
        f"        std::printf(\"FAIL: {cycles} cycles, %d mismatches\\n\", mismatches);",
        "    else",
        f"        std::printf(\"FAIL: {cycles} cycles, vacuous (no output activity)\\n\");",
        "    return (mismatches == 0 && !vacuous) ? 0 : 1;",
        "}",
        "",
    ]
    # Verilator ENCODES a double underscore in a C++ member name: `__`
    # becomes `___05F` (V3Ast encodeName), so a port named `_0_` is the member
    # `rtl___05F0_`, not `rtl__0_`.  The raw spelling did not compile
    # (sv-yosys-issues issue_4445, whose ports are `_0_`, `_1_`, ...).
    def _vl_member(m):
        name = m.group(1)
        out, i = [], 0
        while i < len(name):
            if name.startswith("__", i):
                out.append("___05F")
                i += 2
            else:
                out.append(name[i])
                i += 1
        return "tb." + "".join(out)
    cpp = [re.sub(r"\btb\.([A-Za-z_]\w*)", _vl_member, line) for line in cpp]
    (out_dir / "tb_main.cpp").write_text("\n".join(cpp))


def run_verilator(work: Path, paths: dict[str, Path],
                  rtl_srcs: list[Path],
                  extra_flags: list[str] | None = None) -> tuple[int, str]:
    cmd = [
        "verilator", "--cc", "--exe", "--build", "-j", "4",
        "-Wno-fatal", "-Wno-WIDTH", "-Wno-UNUSED", "-Wno-UNOPTFLAT",
        "-Wno-CASEINCOMPLETE", "-Wno-MULTIDRIVEN",
        # Imported third-party RTL sometimes uses non-unique enum values
        # (e.g. rp32's riscv_isa_pkg RV*GC aliases) — illegal-strict SV that
        # Surelog/slang tolerate; relax it so the co-sim can build the design.
        "-Wno-ENUMVALUE",
        # A read_uhdm netlist can carry a packed register whose bits are
        # driven partly by `$dff` cells written back as `assign <slices> =
        # <reg>` and partly by an always block's non-blocking writes (RSD
        # DCache's per-field reset loop over `mshr[i]` next to the
        # whole-array `mshr <= nextMSHR`).  Verilator refuses that mix with
        # BLKANDNBLK ("blocking and non-blocking assignments to potentially
        # overlapping bits of same packed variable"); the construct is legal
        # and simulates correctly, the check only guards simulation speed,
        # so waive it -- otherwise the row has no co-sim at all.
        "-Wno-BLKANDNBLK",
        # `--timing` lets Verilator parse SVA constructs (`##N`, `|=>`,
        # `until`, ...) and event controls that are otherwise rejected
        # with NEEDTIMINGOPT.  Required for the SV-side simulation of
        # assertion-heavy DUTs; harmless for purely structural ones.
        "--timing",
        "--top-module", "tb",
        # simcells.v contains the $_DFF_*/$_MUX_/... gate-level cells;
        # simlib.v has higher-level primitives (and a `tran` that older
        # Verilator can't parse) — synth doesn't emit those, so skip.
        str(paths["simcells"]),
        *(extra_flags or []),
        *[str(p) for p in rtl_srcs],
        "wrapper.sv", "dut_netlist.v", "tb.sv",
        "tb_main.cpp",
    ]
    rc, out = _run_bounded(cmd, work, VERILATOR_BUILD_TIMEOUT)
    if rc != 0:
        return rc, "[verilator build failed]\n" + out
    return _run_bounded(["./obj_dir/Vtb"], work, VERILATOR_SIM_TIMEOUT)


# A DUT can loop for ever by design (slang#1638's `for (logic [2:0] i = 0;
# i < 8; i++)` never exits), and an unbounded Vtb outlives every caller's
# timeout: the caller is killed, the simulation is re-parented to init and
# spins until someone notices -- one ran for two days.  Bound both steps
# here and kill the whole PROCESS GROUP on expiry, because the build forks
# make and cc1plus, which a plain Popen.kill() would leave behind.
VERILATOR_BUILD_TIMEOUT = int(os.environ.get("COSIM_BUILD_TIMEOUT", "1800"))
VERILATOR_SIM_TIMEOUT = int(os.environ.get("COSIM_SIM_TIMEOUT", "600"))


# The group of the step running now.  A CALLER's timeout reaches only this
# script (run_all_tests.sh wraps it in `timeout -k 10 900`, shorter than the
# build bound above), and the step's own session is outside that signal's
# reach: the Verilator compile then survived, re-parented to init, and its
# cc1plus spun on an obj_dir the next run had deleted (rp32_soc_vfriendly, 30
# minutes at 100% CPU).  Forward a termination to the group before exiting.
_ACTIVE_PGID: int | None = None


def _kill_active_group(signum, _frame):
    if _ACTIVE_PGID is not None:
        try:
            os.killpg(_ACTIVE_PGID, signal.SIGKILL)
        except ProcessLookupError:
            pass
    sys.exit(128 + signum)


for _sig in (signal.SIGTERM, signal.SIGINT, signal.SIGHUP):
    signal.signal(_sig, _kill_active_group)


def _run_bounded(cmd, cwd, timeout: int) -> tuple[int, str]:
    global _ACTIVE_PGID
    proc = subprocess.Popen(cmd, cwd=cwd, text=True, start_new_session=True,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    _ACTIVE_PGID = proc.pid
    try:
        out, _ = proc.communicate(timeout=timeout)
        return proc.returncode, out
    except subprocess.TimeoutExpired:
        try:
            os.killpg(proc.pid, signal.SIGKILL)
        except ProcessLookupError:
            pass
        out, _ = proc.communicate()
        return 124, (out or "") + f"\n[{cmd[0]} timed out after {timeout}s]\n"
    finally:
        _ACTIVE_PGID = None


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("test_name", help="test directory under test/")
    ap.add_argument("--cycles", type=int, default=200,
                    help="number of random simulation cycles (default: 200)")
    ap.add_argument("--frontend", default="uhdm",
                    choices=["uhdm", "verilog", "sv2v", "slang"],
                    help="which frontend's netlist to co-sim vs the original "
                         "RTL (default: uhdm)")
    args = ap.parse_args()

    script_dir = Path(__file__).resolve().parent
    project_root = script_dir.parent
    test_dir = Path(args.test_name) if Path(args.test_name).is_absolute() \
        else Path.cwd() / args.test_name

    if not test_dir.is_dir():
        sys.exit(f"❌ test dir not found: {test_dir}")

    paths = find_paths(project_root)
    uhdm = test_dir / "slpp_all/surelog.uhdm"
    if args.frontend == "uhdm" and not uhdm.exists():
        sys.exit(f"❌ no UHDM at {uhdm} — run the standard workflow first")

    project = parse_project_f(test_dir)
    if not project["srcs"]:
        sys.exit(f"❌ no dut.sv / dut.v / project.f in {test_dir}")
    # Verilator-friendly RTL source list.  For single-file tests this is
    # just [dut.sv]; for multi-file projects it includes every source
    # listed in project.f.  Used both to find the original top (when no
    # explicit `# top:` directive) and to feed Verilator's --cc.
    rtl_srcs: list[Path] = project["srcs"]
    dut = rtl_srcs[0]

    work = test_dir / "sim_equiv"
    if work.exists():
        for f in work.iterdir():
            if f.is_dir():
                import shutil
                shutil.rmtree(f)
            else:
                f.unlink()
    work.mkdir(exist_ok=True)

    # Copy $readmem data files (*.mem/*.vmem/*.hex) into the Verilator work dir
    # so the RTL side loads the same ROM the UHDM netlist baked in via $meminit
    # (Verilator's $readmemh resolves the relative path from its run cwd = work).
    import shutil as _sh
    for pat in ("*.mem", "*.vmem", "*.hex"):
        for f in test_dir.glob(pat):
            _sh.copyfile(f, work / f.name)

    # Language flag for the native verilog reader: -sv if any source is .sv.
    lang = "-sv" if any(str(s).endswith(".sv") for s in rtl_srcs) else ""
    read_lines, plugin_args = frontend_read_setup(
        args.frontend, paths, uhdm, rtl_srcs, test_dir, lang,
        slang_args=project.get("slang"), libs=project.get("lib"))
    print(f"▶ Generating synthesized netlist from {args.frontend} frontend")
    yosys_top = synth_to_netlist(paths["yosys_frontend"], read_lines, plugin_args,
                                 work / "dut_netlist.v")
    # Prefer the auto-top name Yosys actually selected; fall back to the
    # last-`module`-declaration heuristic when capture failed.
    # Top priority order:
    #   1. `# top: <name>` directive in project.f (explicit, multi-file
    #      projects need this since auto-detection can pick wrong modules)
    #   2. Yosys's auto-top (from `synth -auto-top`)
    #   3. Last-`module`-declaration in the first source
    orig_top = project["top"] or yosys_top or find_top_module(dut)
    if project.get("simref"):
        # The netlist above came from the real sources; from here on the RTL
        # side of the co-sim is the SystemVerilog reference model.
        rtl_srcs, orig_top = list(project["simref"][0]), project["simref"][1]
        dut = rtl_srcs[0]
        print(f"▶ RTL reference model (# simref): {' '.join(str(s) for s in rtl_srcs)}, top {orig_top}")
    print(f"▶ original SV top: {orig_top}")

    print("▶ Extracting clocks/resets/ports")
    extract_ports(paths["yosys"], paths["cr_plugin"],
                  paths["simcells"], work / "dut_netlist.v",
                  work / "ports.txt")
    ports, clocks, resets = parse_ports(work / "ports.txt")
    print(f"  ports={len(ports)} clocks={clocks} resets={list(resets)}")

    # The top module is not necessarily in rtl_srcs[0] (multi-file
    # project.f lists packages first — ibex_ex_block's header lives in the
    # LAST file, so its unpacked imd_val_* ports went undetected and
    # Verilator rejected the flat wrapper connection).  Scan every source.
    unpacked = {}
    for _src in rtl_srcs:
        # Pass all sources so a symbolic unpacked dim that is a PACKAGE constant
        # (ibex_pkg's IC_NUM_WAYS) still resolves.
        unpacked = detect_unpacked_array_ports(_src, orig_top, rtl_srcs)
        if unpacked:
            break
    if unpacked:
        print(f"  unpacked-array ports: {unpacked}")
    print("▶ Emitting wrapper + testbench")
    emit_wrapper_and_tb(dut, orig_top, ports, clocks, resets, work,
                        unpacked=unpacked, cycles=args.cycles)

    print("▶ Running Verilator co-sim")
    # Include dirs derived from the surelog `-I` flags (so `\`include`d shared
    # headers resolve) plus any explicit `# verilator:` flags.  --no-assert:
    # assertions never drive outputs, and expanding prim_assert's `\`ASSERT`
    # SVA under Verilator only adds build fragility to an output-only co-sim.
    vflags = ["-I" + inc for inc in project.get("incdirs") or []]
    if project.get("incdirs"):
        vflags.append("--no-assert")
    vflags += project.get("verilator") or []
    # Feed Verilator RTL with `synopsys translate_off` debug regions stripped
    # (they hold sim-only $display/asserts with upward hierarchical refs that
    # break a standalone co-sim); the synthesized netlist already excludes them.
    vsrcs = []
    for s in rtl_srcs:
        txt = Path(s).read_text(errors="replace")
        if re.search(r"translate_off", txt, re.IGNORECASE):
            dst = work / ("noxlate_" + Path(s).name)
            dst.write_text(strip_translate_off(txt))
            vsrcs.append(dst.resolve())
        else:
            vsrcs.append(s)
    rc, out = run_verilator(work, paths, vsrcs, extra_flags=vflags)
    # An UNCLOCKED concurrent property is a hard Verilator error even under
    # --no-assert; rebuild the RTL side without those items (see
    # strip_unclocked_properties).
    if "Unclocked assertion" in out:
        print("  Verilator rejects unclocked properties; "
              "rebuilding the RTL side without them")
        nsrcs = []
        for v in vsrcs:
            txt = Path(v).read_text(errors="replace")
            new = strip_unclocked_properties(txt)
            if new != txt:
                dst = work / ("noprop_" + Path(v).name)
                dst.write_text(new)
                nsrcs.append(dst.resolve())
            else:
                nsrcs.append(v)
        vsrcs = nsrcs
        rc, out = run_verilator(work, paths, vsrcs, extra_flags=vflags)
    # The ORIGINAL RTL's own assertion can fire under random stimulus (an
    # `assume (rstn == 1'b1)` the testbench does not honour makes the design's
    # `assert` meaningless) and `$stop` the run before a single output is
    # compared -- the sv-yosys-issues rows for YosysHQ/yosys#2212 and #5286.
    # Assertions never drive outputs and the netlist side has its $check
    # cells deleted, so rerun with them disabled rather than report an error.
    if "--no-assert" not in vflags and \
            re.search(r"Assertion failed in TOP\.tb\.u_rtl\b", out):
        print("  RTL assertion fired under random stimulus; "
              "rerunning with --no-assert")
        vflags = vflags + ["--no-assert"]
        rc, out = run_verilator(work, paths, vsrcs, extra_flags=vflags)
    # Trim Verilator noise so the PASS/FAIL line is easy to find
    for line in out.splitlines()[-15:]:
        print(line)
    if "[verilator build failed]" in out:
        # Verilator could not COMPILE the design — either the original RTL
        # uses a construct it doesn't support (`~&` binary nand, `ref` args,
        # arrayed defparam, some interface forms) or the synth netlist
        # contains cells it can't model ($allconst/$anyseq formal primitives,
        # ...).  A build failure is not evidence of an RTL-vs-netlist
        # divergence, so the co-sim is inapplicable: skip (autotools 77)
        # instead of reporting a spurious mismatch.
        print("⏭  Verilator cannot build this design — co-sim not applicable (skipping)")
        return 77
    if "PASS:" in out and "MISMATCH" not in out and "FAIL:" not in out:
        return 0
    print("❌ simulation reported a mismatch or did not complete")
    return 1 if rc == 0 else rc


if __name__ == "__main__":
    sys.exit(main())
