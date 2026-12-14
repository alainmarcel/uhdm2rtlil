#!/usr/bin/env python3
"""ext_flow.py <family> [module ...] [--filter RE] [--jobs N] [--cycles N]
                        [--no-cosim] [--survey] [--uhdm-only] [--out rows.json]

Generic per-module equivalence sweep for an EXTERNAL IP repository described
by test/ext_ip/<family>.json (no vendored copy: the repo is fetched at a pinned
commit under $EXT_IP_ROOT, default ~/ext).  For every module of the manifest
(or every module found under its source roots when "modules" is "auto"):

  1. dependency closure of the module's sources (identifier scan over the
     roots, packages first — the same closure the Pavona per-IP campaigns use)
  2. Surelog + read_uhdm  vs  read_slang, SAT-mitered from reset (bounded)
  3. structural opt-check (undriven nets after read_uhdm; hierarchy -check)
  4. Verilator co-sim of the read_uhdm and read_slang netlists against the
     behavioural RTL (test/netlist_cosim.py), unless --no-cosim / --survey

Writes <work>/rows.json in core_sweep's row schema and prints the table.
"--survey" only elaborates (read_uhdm / read_slang), no miter, no co-sim: the
first pass on a new repository.

Manifest keys:
  repos:    [{"url", "commit", "dir"}]   dir is relative to $EXT_IP_ROOT
  roots:    [glob, ...]                  source roots, relative to $EXT_IP_ROOT
  incdirs:  [dir, ...]                   relative to $EXT_IP_ROOT
  harness_incdirs: [dir, ...]            relative to test/ext_ip -- for a header
                                         the REPOSITORY does not ship (see
                                         stubs/prim_assert.sv)
  harness_srcs: [file, ...]              relative to test/ext_ip -- compiled
                                         FIRST, for a macro header a file uses
                                         without including it
  defines:  ["SYNTHESIS", ...]
  modules:  "auto" | [{"name", "seq", "timeout", "want", "top"?}]
  exclude:  [regex, ...]                 module names to skip in auto mode
  seq / timeout / want:                  defaults for auto mode
  overrides: {name: {"want", "seq", "timeout", "note", "cosim"}}
                                         per-module entries merged into the auto
                                         list: a row that is NOT a reader defect
                                         (unique-case violation stimulus, a
                                         latch-vs-X class) keeps its verdict
                                         and says why in the note column;
                                         "cosim": "artefact" renders its
                                         `N div (slang clean)` as
                                         `⚠ artefact (N div, adjudicated)`
"""
import argparse, concurrent.futures as cf, glob, json, os, re, shlex, subprocess, sys, time
from pathlib import Path

HERE = Path(__file__).resolve().parent
TEST = HERE.parent
ROOT = TEST.parent
Y = ROOT / "out/current/bin/yosys"
P = ROOT / "build/uhdm2rtlil.so"
S = ROOT / "build/third_party/Surelog/bin/surelog"
# Surelog's -synth (UHDM SynthSubset: drops file I/O, randomisation, classes,
# fork/wait; keeps $display, severity tasks and assertions), as read_sv passes
# it.  SURELOG_SYNTH_FLAG= (empty) turns it off for an A/B measurement.
SYNTH_FLAGS = os.environ.get("SURELOG_SYNTH_FLAG", "-synth").split()
EXT = Path(os.environ.get("EXT_IP_ROOT", os.path.expanduser("~/ext")))

# Source-closure size above which the textual UHDM dump is suppressed (2 MB),
# and the Surelog wall-clock budget, which scales with the closure: the flat
# 900 s was written for hand-sized modules and is not enough for a generated
# whole-core top.
DUMP_LIMIT = 2 << 20   # a manifest may lower it ("dump_limit_mb")


def text_dump_wanted():
    """Whether Surelog should also print the TEXTUAL UHDM dump (`-d uhdm`).

    It is a local debugging aid and nothing in the harness reads it back, but
    it is not small: RSD MemoryIssueStage (a 2 MB-closure row) dumps 53 M
    lines, 2.1 GB, and does not finish inside the 900 s read budget.  On a
    16 GB runner that got RSD shard 6 killed outright, and core-v-mcu,
    opentitan-ip and veer-eh2 rows dump 0.4-1.7 GB too.  So it is off under
    CI (GitHub Actions always sets CI) and on locally; UHDM_TEXT_DUMP=1 / 0
    overrides either way.
    """
    if UHDM_ONLY:
        return False
    v = os.environ.get("UHDM_TEXT_DUMP")
    if v is not None:
        return v not in ("", "0")
    return not os.environ.get("CI")
# Closure size above which the design is checked hierarchically instead of flat.
FLATTEN_LIMIT = 8 << 20
# Optional manifest cap ("max_closure_mb"): a module whose source closure is
# larger is reported as skipped (not comparable) without running Surelog.
# Surelog's peak memory grows with the closure (~0.25 GB per MB of generated
# firtool RTL: XiangShan's 151 MB XSTop needs 36 GB), so a hosted 16 GB runner
# can sweep the 1994 XiangShan core modules under 16 MB but not the 8
# top-level blocks above it; those get an honest row instead of an OOM kill
# that takes the shard down.
MAX_CLOSURE_BYTES = 0
ALWAYS_SRCS = []
# "unit_imports": packages the DESIGN's own build imports into $unit from an
# earlier file of its filelist (caliptra-ss's mci_lcc_st_trans.vf compiles
# caliptra_prim_mubi4_sync.sv, whose file-scope `import caliptra_prim_mubi_pkg::*;`
# is what makes a bare `MuBi4True` in mci_lcc_st_trans.sv legal).  A closure
# built by identifier scan never carries that file, so every tool was handed a
# module the design itself never compiles standalone.  The harness writes the
# same imports into one small file placed right after the closure's packages.
UNIT_IMPORTS = []
# Extra read_slang flags from the manifest ("slang_flags").  caliptra-ss needs
# --single-unit: VeeR's `css_mcu0_RV_BUILD_AXI4` comes from a defines header
# listed as a SOURCE in its flist, and without single-unit the macro dies at
# the end of that file, so the wrapper's `.*` finds no AXI ports.
SLANG_FLAGS = ""


# A family's manifest may raise the floor ("read_timeout", seconds): earlgrey's
# chip top reads 12 MB of source in ~15 min, right at the 900 s floor.
READ_TIMEOUT = 0
# --uhdm-only: stop a row once Surelog has written the UHDM database.
UHDM_ONLY = False
# It also leaves out the interface-port and flat-port wrappers, which exist
# for read_slang and the port-by-port testbench, and the text dump.


def _sl_timeout(src_bytes):
    return max(900, READ_TIMEOUT, min(4 * 3600, int(src_bytes / (1 << 20)) * 20))


def sh(cmd, cwd=None, timeout=None, env=None):
    try:
        p = subprocess.run(cmd, cwd=cwd, text=True, timeout=timeout, env=env,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, errors="replace")
        return p.returncode, p.stdout
    except subprocess.TimeoutExpired as e:
        # TimeoutExpired.stdout is BYTES even when subprocess.run was given
        # text=True (the child is killed mid-stream, so the decoder never
        # runs).  Concatenating a str to it raised TypeError from inside the
        # HANDLER, which killed the whole sweep process: the verilog-ethernet
        # job died the moment one read_slang hit the 600 s cap and published
        # an empty "0/0 modules" report.  core_sweep.py already decodes here.
        out = e.stdout or ""
        if isinstance(out, (bytes, bytearray)):
            out = out.decode(errors="replace")
        return 124, out + "\nTIMEOUT"



def sh_log(cmd, log, cwd=None, timeout=None):
    """sh(), but the output goes STRAIGHT to the file `log`, never into this
    process: a Surelog text dump is gigabytes, and sh() held all of it (2.1 GB
    resident for a whole row, 8.7 GB at the peak while decoding it).  Returns
    the exit code; a timeout appends the same TIMEOUT marker sh() returns."""
    with open(log, "w", errors="replace") as f:
        try:
            return subprocess.run(cmd, cwd=cwd, timeout=timeout,
                                  stdout=f, stderr=subprocess.STDOUT).returncode
        except subprocess.TimeoutExpired:
            f.flush()
            f.write("\nTIMEOUT")
            return 124


def _capped(cmd, surelog=False):
    """Cap the address space when MEM_LIMIT_KB is set.

    `surelog=True` takes SURELOG_MEM_LIMIT_KB instead when that is set: a
    family whose whole-core rows need more address space for Surelog alone
    (BlackParrot: 13-19 GB virtual against 9.5-14.3 GB resident) raises only
    that step, and its miters and co-sims keep MEM_LIMIT_KB.

    The miter and the co-sim already do this; Surelog and the two elaborations
    did not, and for an ext family those run FIRST.  A blowup there does not
    fail the row, it takes the whole runner down -- "The runner has received a
    shutdown signal ... exit code 143" -- which is how the cvw family had the
    external-IP nightly red for six nights straight, burying every other
    family's result behind a failed workflow.  Capped, the row fails on its own
    and the rest of the sweep still reports.
    """
    mem = (surelog and os.environ.get("SURELOG_MEM_LIMIT_KB")) \
        or os.environ.get("MEM_LIMIT_KB")
    if not mem:
        return cmd
    return ["bash", "-c", f"ulimit -Sv {mem}; exec \"$@\"", "--"] + [str(c) for c in cmd]


# ----------------------------------------------------------------- closure
class Closure:
    """Identifier-scan dependency closure over the manifest's source roots."""

    def __init__(self, roots, exts=(".sv", ".v"), exclude_srcs=()):
        self.defs, self.files, self.macros = {}, {}, {}
        # "exclude_srcs": files of the roots the closure must never pick --
        # caliptra-ss's vendored OpenTitan ast/ files want the prim_pkg of
        # THEIR era (`prim_pkg::impl_e`); today's OpenTitan ships a prim_pkg
        # without it, so the harness supplies the legacy one (stubs/prim_pkg.sv,
        # a harness root) and the checkout's copy is excluded here.
        excl = [re.compile(x) for x in exclude_srcs]
        self.mod_files = {}
        # EVERY definition of a name, not just the first: this style of
        # repository keeps independent designs side by side and the same module
        # name can mean two different things (XS-Verilog-Library has two
        # `radix_4_sign_coder`, one with `quot_o` and one with `quo_o`).  The
        # first alphabetically won, so int_div_radix_4_v1 was swept against
        # int_div_radix_16_v4's copy and read_slang reported "port 'quot_o'
        # does not exist" -- our closure, not its limitation.
        self.all_defs = {}
        # Names declared as an INTERFACE.  They stay in defs/mod_files (the
        # closures need them) but are not sweepable TOPS: read_uhdm reports
        # "Module 'X' not found!" and read_slang refuses one too, so every
        # such row was a harness artefact (caliptra-ss axi_mem_if, cif_if,
        # css_mcu0_el2_mem_if, mci_mcu_sram_if).
        self.iface_defs = set()
        for r in roots:
            # a root given as an absolute path is a HARNESS root (test/ext_ip/...)
            for pat in (r if os.path.isabs(r) else str(EXT / r),):
                for f in sorted(glob.glob(pat, recursive=True)):
                    if not os.path.isfile(f) or not f.endswith(exts):
                        continue
                    if any(x.search(f) for x in excl):
                        continue
                    t = open(f, errors="replace").read()
                    is_pkg = False
                    # Scan DECLARATIONS, not prose: the bare regex matched
                    # " * module and its parameterization needs." in
                    # tlul_adapter_reg.sv and swept a module named `and`.
                    # Comments are blanked line-count-preservingly so the
                    # `define scan below still sees the original text.
                    scan = _strip_comments(t)
                    for m in re.finditer(r"^[ \t]*(module|interface)\s+(\w+)([^\n]*)", scan, re.M):
                        kind, name, rest = m.group(1), m.group(2), m.group(3)
                        # A module declared inside a `define body with token
                        # pasting (`module css_mcu0_ram_``depth``x``width(`,
                        # caliptra-ss css_mcu0_mem_lib.sv) has no such name:
                        # the regex captured the prefix.
                        if rest.startswith("``") or rest.startswith("`"):
                            continue
                        self.defs.setdefault(name, f)
                        self.mod_files.setdefault(name, f)
                        self.all_defs.setdefault(name, []).append(f)
                        if kind == "interface":
                            self.iface_defs.add(name)
                    for p in re.findall(r"^\s*package\s+(\w+)", t, re.M):
                        self.defs.setdefault(p, f)
                        self.all_defs.setdefault(p, []).append(f)
                        is_pkg = True
                    self.files.setdefault(f, is_pkg)
                    lines = t.split("\n")
                    i = 0
                    while i < len(lines):
                        m = re.match(r"\s*`define\s+(\w+)", lines[i])
                        if m:
                            name, body = m.group(1), [lines[i]]
                            while lines[i].rstrip().endswith("\\") and i + 1 < len(lines):
                                i += 1
                                body.append(lines[i])
                            self.macros[name] = "\n".join(body)
                        i += 1
        self._mcache, self._tcache = {}, {}

    def _macro_refs(self, mname, seen=None):
        if mname in self._mcache:
            return self._mcache[mname]
        seen = seen or set()
        if mname in seen:
            return set()
        seen.add(mname)
        toks = set(re.findall(r"[A-Za-z_]\w*", self.macros.get(mname, "")))
        r = toks & set(self.defs)
        for sub in toks & set(self.macros):
            r |= self._macro_refs(sub, seen)
        self._mcache[mname] = r
        return r

    def refs(self, f):
        if f in self._tcache:
            return self._tcache[f]
        txt = re.sub(r"//[^\n]*", "", open(f, errors="replace").read())
        txt = re.sub(r"/\*.*?\*/", "", txt, flags=re.S)
        # A `modport <name>` LABEL is not a dependency.  RSD names every client
        # module as a modport of the interface it talks to -- FetchStageIF
        # declares `modport BranchPredictor(...)` -- so the identifier scan read
        # the label as an instantiation of that module, pulled its file, pulled
        # the interfaces IT talks to, and so on: every RSD module's closure was
        # the WHOLE core (141 files, 1.02 MB), which is why Surelog needed
        # ~12 GB and 165 s per row.  Dropping just the label leaves a real
        # instantiation of the same name untouched (it is a separate token
        # occurrence) and takes the median closure to 20 files / 158 KB.
        txt = re.sub(r"\bmodport\s+\w+", "modport", txt)
        toks = set(re.findall(r"[A-Za-z_]\w*", txt))
        r = toks & set(self.defs)
        for mname in toks & set(self.macros):
            r |= self._macro_refs(mname)
        self._tcache[f] = r
        return r

    def resolve(self, name, anchor):
        """The definition of `name` nearest to `anchor` in the tree."""
        cands = self.all_defs.get(name) or ([self.defs[name]] if name in self.defs else [])
        if len(cands) < 2:
            return cands[0] if cands else None
        def score(f):
            a, b = os.path.dirname(anchor).split(os.sep), os.path.dirname(f).split(os.sep)
            n = 0
            for x, y in zip(a, b):
                if x != y:
                    break
                n += 1
            return n
        return sorted(cands, key=lambda f: (-score(f), f))[0]

    def closure(self, target):
        anchor = self.defs.get(target, "")
        seen, st, pick = set(), [target], {}
        while st:
            n = st.pop()
            if n in seen or n not in self.defs:
                continue
            seen.add(n)
            pick[n] = self.resolve(n, anchor) or self.defs[n]
            for r in self.refs(pick[n]):
                if r in self.defs and r not in seen:
                    st.append(r)
        files = {pick[n] for n in seen}
        # packages first, in dependency order (a package may import another)
        pkgs = [f for f in files if self.files.get(f)]
        rest = sorted(f for f in files if not self.files.get(f))
        ordered, placed = [], set()

        def place(f, stack=()):
            if f in placed or f in stack:
                return
            for r in self.refs(f):
                g = self.defs.get(r)
                if g and g != f and self.files.get(g):
                    place(g, stack + (f,))
            placed.add(f)
            ordered.append(f)
        for f in sorted(pkgs):
            place(f)
        return ordered + rest


# ----------------------------------------------------------------- one module
# Errors that mean "this module cannot be elaborated standalone with its DEFAULT
# parameters", as opposed to "read_slang cannot handle this construct".  The
# distinction matters: the first is a property of the sweep (we picked a
# meaningless parameterisation), the second may be hiding a real frontend gap,
# so only the first is allowed to become a skip.
_DEFAULT_ELAB_ERRORS = (
    "invalid member access for type",   # struct port typed by `parameter type X = logic`
    "value must be positive",           # a width computed from a default parameter
    "cannot index into",                # array port degraded to a scalar
    "is not a class, package, or type", # type parameter used as a scope
)


def slang_failure_reason(log: str) -> str:
    """The one line of a failed read_slang log worth putting in the report.

    slang prints one `<file>:<line>:<col>: error: ...` diagnostic per problem
    and yosys then aborts with the generic `ERROR: Design elaboration failed;
    see full log for details`.  Yosys 0.68 flushed the diagnostics first;
    0.69 emits the generic line BEFORE them, so "first line mentioning error"
    turned every reason column into the same useless sentence (the 2026-09-28
    ext sweep on the 0.69 branch: 354 of 544 caliptra-ss rows changed text and
    none changed verdict).  Prefer the diagnostic wherever it lands; the
    generic line is the fallback for a failure that produced none.
    """
    diag = re.search(r"^[^\n]*\berror: [^\n]*", log, re.M)
    if diag:
        return diag.group(0)
    if log.rstrip().endswith("TIMEOUT"):
        # A read that never finished is a fact about read_slang, and the row
        # used to carry an EMPTY reason for it -- which reads as "no idea"
        # (verilog-ethernet eth_phy_10g, eth_mac_phy_10g_tx: 600 s each once the
        # unroll limit let them start at all).
        return "read_slang did not finish within the sweep's 600 s budget"
    generic = re.search(r"(ERROR|error)[^\n]*", log)
    return generic.group(0) if generic else ""


def _defaults_unelaboratable(files, mod, slang_out):
    """True when read_slang's rejection is caused by the module's own DEFAULT
    parameters rather than by a construct read_slang does not support.

    Requires BOTH signals, so a slang limitation is never silently skipped:
      * the error text is one of the default-parameterisation failures above, and
      * the module actually declares a `parameter type`, i.e. it is meant to be
        instantiated with real types bound by a parent.
    """
    if not any(e in (slang_out or "") for e in _DEFAULT_ELAB_ERRORS):
        return False
    pat = re.compile(r"\bmodule\s+" + re.escape(mod) + r"\b")
    for f in files:
        try:
            src = open(f, "r", errors="replace").read()
        except OSError:
            continue
        mm = pat.search(src)
        if not mm:
            continue
        # header = everything up to the end of the port list
        head = src[mm.start():mm.start() + 8000]
        if re.search(r"parameter\s+type\s+\w+", head):
            return True
    return False


def _degenerate_ports(il_path, top):
    """Ports whose declared width came out of a parameter that is 0 by default.

    `parameter type req_t = logic` or `parameter int MaxIds = 0` makes a port
    `logic [MaxIds-1:0]`, i.e. `[-1:0]` -- which RTLIL writes as a NEGATIVE
    offset (`upto offset -1`).  A design cannot legally have such a port; it is
    only ever reached by reading a module standalone with defaults its author
    never intended, the same situation `_defaults_unelaboratable` already
    skips.  It slips past that check when read_slang accepts the degenerate
    declaration instead of erroring on it, and then shows up as undriven bits
    and a spurious `differs` (the two frontends normalise `[-1:0]` differently:
    read_uhdm keeps `upto offset -1`, read_slang rewrites it to `[1:0]`).

    PULP's axi does this in five modules -- axi_xbar, axi_xp,
    axi_interleaved_xbar, axi_xbar_unmuxed (type params) and
    axi_id_remap_table (`MaxUniqInpIds = 0`).
    """
    names, inmod = [], False
    try:
        for line in open(il_path, errors="replace"):
            if line.startswith("module "):
                inmod = line.strip() == "module \\" + top
                continue
            if not inmod:
                continue
            if line.startswith("end"):
                break
            mm = re.match(r"\s+wire\s+.*\boffset\s+(-\d+)\b.*\b(?:input|output|inout)\s+\d+\s+\\(\S+)\s*$",
                          line.rstrip("\n"))
            if mm:
                names.append(mm.group(2))
    except OSError:
        pass
    return names




def _with_wrapper_packages(cl, files, wrapper):
    """The GENERATED binding wrapper can reference a package the module itself
    never mentions -- gen_param_wrapper emits `typedef axi_pkg::xbar_rule_32_t
    rule_t` for a rule type -- and the closure was built from the module, so
    that package is not in it.  read_slang then refuses the design ("unknown
    class or package 'axi_pkg'") and the row is reported as a slang
    limitation, when the truth is that WE handed it an incomplete project.
    Six axi rows read that way.

    Worse, Surelog accepts the unresolved package quietly, so read_uhdm
    "reads" the module and every type that came from the package is wrong
    without a word.  Pulling the package into the closure fixes both halves.
    """
    have = set(files)
    extra = []
    try:
        txt = open(wrapper, errors="replace").read()
    except OSError:
        return files
    for pkg in sorted(set(re.findall(r"\b(\w+)\s*::", txt))):
        f = cl.defs.get(pkg)
        if not f or f in have:
            continue
        for g in cl.closure(pkg):
            if g not in have:
                have.add(g)
                extra.append(g)
    # Packages must precede their users for a per-file compilation unit.
    return extra + files


def _iface_port_wrapper(w, fam, mod, files, def_flags=(), inc_flags=(), src_bytes=0):
    """Wrap away an INTERFACE port so the module has a top level read_slang can
    take.

    A SystemVerilog interface port becomes one dotted escaped name per member
    in every RTLIL frontend, and read_slang refuses a top with an unconnected
    one ("top-level module 'X' has unconnected interface port 's_axi_w_if'") --
    39 rows across axi and caliptra-ss were reported as a read_slang limitation
    for it.  CLAUDE.md has said all along that this is a testbench limitation
    and that the fix is to hand the tools a module whose top level has no
    interface ports; test/gen_iface_wrapper.py generates exactly that and the
    chip flow has used it for a year.  The external-IP flow simply never called
    it.

    The manifest goes along so the wrapper binds the width parameters too: a
    module written for an interface port is written to be configured, and both
    sides default to zero (axi_cut_intf `ADDR_WIDTH = 0`, AXI_BUS
    `AXI_ADDR_WIDTH = 0`), so without it the row merely trades its
    interface-port rejection for a negative-range one."""
    out = w / f"{mod}_ifc.sv"
    man = HERE / f"{fam}.json"
    extra = ["--manifest", str(man)] if man.exists() else []
    # The netlist the generator reads must be the BARE module's, and it gets a
    # FILE OF ITS OWN: the main read below writes the WRAPPER's netlist to
    # uhdm_hier.il, so sharing that name makes the wrapper depend on whether
    # this row has run before -- see the bootstrap guard.
    bare = w / "bare_hier.il"
    def _gen():
        return sh([sys.executable, str(TEST / "gen_iface_wrapper.py"), "--from-decl",
                   *extra, str(bare), mod, str(out), *files],
                  timeout=300)
    rc, log = _gen()
    # An interface whose MEMBERS are declared over a type taken from another
    # interface port (tnoc_flit_if's `typedef types.tnoc_flit`) cannot be
    # restated in a port list, so the generator wants the ELABORATED widths
    # instead -- but the wrapper is built before this row's first read, so on a
    # fresh work directory there is no netlist to read them from.  Elaborate the
    # BARE module once, just for bare_hier.il, and ask again.  Without this the
    # row depends on whether a previous run left a netlist behind, which is how
    # tnoc_dummy_node went from `elab-fail` to `equivalent` only on a SECOND
    # invocation -- not something a nightly can rely on.
    # Bootstrap on the MARKER ALONE.  Guarding it on the netlist's absence
    # instead made the row depend on its own history: the main read leaves the
    # WRAPPER's netlist in uhdm_hier.il, which holds `tnoc_packet_serializer_flat`
    # and a `$paramod\tnoc_packet_serializer\...` copy but no plain
    # `\tnoc_packet_serializer`, so a SECOND invocation found the file present,
    # skipped the bootstrap, got no ports out of it and fell back to --from-decl
    # -- which is the path that cannot restate `types.tnoc_flit` and emits
    # `.types(types_i.)`.  tnoc_packet_serializer therefore read
    # `❌ 189 div` on a clean work directory and `elab-fail` on every re-run.
    # The marker is printed exactly when the generator could not use the file
    # it was given, which is the condition that wants a bootstrap; when
    # bare_hier.il is already good no marker appears and this is skipped.
    if "NEEDS-NETLIST" in (log or ""):
        bw = w / "_bootstrap"
        subprocess.run(["rm", "-rf", str(bw)])
        bw.mkdir(parents=True, exist_ok=True)
        brc, bout = sh(_capped([str(S), "-parse", *SYNTH_FLAGS, *def_flags, *inc_flags,
                                "-top", mod, *files], surelog=True),
                       cwd=bw, timeout=_sl_timeout(src_bytes))
        (bw / "surelog.log").write_text(bout or "")
        # The same test the main read uses: a NON-EMPTY database, whatever
        # the exit code.  Surelog exits non-zero on a non-fatal [ERROR] --
        # tnoc's `UH0738 Undefined task or function "is_last_header_flit"`
        # (a generate-scope function called before its declaration) -- while
        # still writing a complete database; requiring rc 0 skipped the
        # bootstrap, so the generator fell back to --from-decl and emitted
        # `.types(types_i.)`, and tnoc_router / tnoc_fabric read `elab-fail`
        # on a wrapper syntax error without ever reaching the reader.
        bu = bw / "slpp_all" / "surelog.uhdm"
        if bu.exists() and bu.stat().st_size > 0:
            (bw / "boot.ys").write_text(
                f"read_uhdm slpp_all/surelog.uhdm\nhierarchy -top {mod}\n"
                f"write_rtlil -readable ../bare_hier.il\n")
            krc, kout = sh(_capped([str(Y), "-q", "-m", str(P), "boot.ys"]),
                           cwd=bw, timeout=_sl_timeout(src_bytes))
            (bw / "boot.log").write_text(kout or "")
        if bare.exists():
            rc, log2 = _gen()
            log = (log or "") + "\n# bootstrapped a netlist for the wrapper\n" + (log2 or "")
    (w / "ifacebind.log").write_text(log or "")
    if rc != 0 or not out.exists():
        return None
    return str(out), f"{mod}_flat"


def _config_wrapper(w, fam, mod, files):
    """Bind a module's CONFIGURATION parameter (`#(parameter cvw_t P)`, no
    default) so read_slang can make it a top level.

    cvw is written around one struct parameter that carries the whole
    configuration and has NO default -- `module alu import cvw::*; #(parameter
    cvw_t P)` -- and the repository supplies the value as an INCLUDE
    (`config/shared/parameter-defs.vh` builds `localparam cvw_t P` out of the
    132 localparams in `config/rv64gc/config.vh`).  Read standalone the
    parameter is unbound, so read_slang refuses the module as a top level and
    136 cvw rows were reported as "read_slang cannot read this design" when we
    had simply never handed it the configuration.  See gen_config_wrapper.py."""
    out = w / f"{mod}_cfg.sv"
    rc, log = sh([sys.executable, str(HERE / "gen_config_wrapper.py"),
                  "--module", mod, "--manifest", str(HERE / f"{fam}.json"),
                  "--out", str(out), *files], timeout=300)
    (w / "cfgbind.log").write_text(log or "")
    if rc != 0 or not out.exists():
        return None
    return str(out), f"{mod}_cfg"



def _value_bind_possible(fam, mod, files):
    """True when the manifest can bind this module's DEGENERATE value parameters.

    A sweep reads every module at its DEFAULT parameters, and this style of RTL
    writes `parameter int unsigned ADDR_WIDTH = 0` to mean "you must override
    me".  Left alone the module is not a legal configuration at all, and the
    diagnostics say so in a dozen different voices -- "value must be positive",
    "cannot select range of [4:4] from 'id_t'", "value must not have any unknown
    bits", the design's own `$fatal`.  None of those is a read_slang limitation,
    and reporting them as one is what this checks for: if the module declares a
    zero-defaulted value parameter whose NAME the family manifest has a rule
    for, the row deserves a second attempt with those values bound.
    """
    man_p = HERE / f"{fam}.json"
    if not man_p.exists():
        return False
    rules = (json.loads(man_p.read_text()).get("bind") or {}).get("values") or []
    if not rules:
        return False
    pat = re.compile(r"\bmodule\s+" + re.escape(mod) + r"\b")
    for f in files:
        try:
            src = open(f, "r", errors="replace").read()
        except OSError:
            continue
        mm = pat.search(src)
        if not mm:
            continue
        head = src[mm.start():mm.start() + 8000]
        # Any value parameter the manifest has a rule for.  NOT just the ones
        # defaulted to zero: VeeR's `css_mcu0_rvdffe #(parameter WIDTH=1)`
        # `$error`s unless WIDTH >= 8, so its own default is an illegal
        # configuration too.  This only ever runs after the module has already
        # failed to elaborate, and a retry that does not come out comparable is
        # thrown away, so a loose candidate test costs one extra read at worst.
        # ... and a parameter with NO default at all (cvw's `parameter logic
        # READ_ONLY`, `parameter UART_PRESCALE`, hdmi's `parameter real
        # VIDEO_RATE`): no tool can make such a module a top level, so a rule
        # for its name is the only way the row ever measures anything.
        for pm in re.finditer(r"parameter\s+(?:int\s+unsigned|int|bit|logic|integer|real)?"
                              r"[^,()=]*?(\w+)\s*(?:=\s*([^,)\n]+)|(?=\s*[,)]))", head):
            if any(re.search(p, pm.group(1)) for p, _ in rules):
                return True
        return False
    return False


def _bind_wrapper(w, fam, mod, files, values_only=False):
    """Generate a type-bound wrapper for a module whose defaults cannot
    elaborate, and return (wrapper_path, top) -- or None.

    A sweep reads every module standalone, and PULP-style RTL is not written
    for that: `parameter type axi_req_t = logic` plus `mst_req_o.aw_valid`
    means that at its defaults the module takes a member of a 1-BIT LOGIC.
    That is not legal SystemVerilog, so read_slang rejects it and there is no
    reference to judge our netlist against -- 94 of the axi family's 108
    modules were excluded for exactly that reason and only 4 were ever really
    checked.  When the manifest carries a "bind" section, bind the type
    parameters to concrete types instead and sweep the wrapper.

    Only attempted for a module that actually declares `parameter type ... =
    logic`, so nothing that elaborates today changes.
    """
    if not (HERE / f"{fam}.json").exists():
        return None
    man = json.loads((HERE / f"{fam}.json").read_text())
    if not man.get("bind"):
        return None
    pat = re.compile(r"\bmodule\s+" + re.escape(mod) + r"\b")
    declares_type_param = False
    for f in files:
        try:
            src = open(f, "r", errors="replace").read()
        except OSError:
            continue
        mm = pat.search(src)
        if mm and re.search(r"parameter\s+type\s+\w+\s*=\s*logic\b",
                            src[mm.start():mm.start() + 8000]):
            declares_type_param = True
            break
    if not declares_type_param and not values_only:
        return None
    # NOT `<mod>.sv`: a wrapper file whose basename matches the module's own
    # source file shadows it, and the module then never reaches the netlist
    # ("Module `\axi_cut' ... is not part of the design").
    out = w / f"{mod}_bound.sv"
    rc, log = sh([sys.executable, str(HERE / "gen_param_wrapper.py"),
                  "--module", mod, "--manifest", str(HERE / f"{fam}.json"),
                  *(["--values-only"] if values_only else []),
                  "--out", str(out), *files], timeout=300)
    (w / "bind.log").write_text(log or "")
    if rc != 0 or not out.exists():
        return None
    return str(out), f"{mod}_bound"



# --- undriven-net classification -------------------------------------------
# read_uhdm stamps `(* uhdm_src_lhs *)` on every wire the SOURCE assigns
# somewhere (any procedural / continuous LHS, a child's output actual).  An
# undriven net WITHOUT it is one the RTL never assigns under this
# configuration -- cva6's trigger_module registers under SDTRIG=0, id_stage's
# dcache_req_ports_o under RVZCMT=0, the CLAUDE.md source-class table --
# which read_slang hides by driving a constant X.  Only an undriven net WITH
# the attribute is a driver the reader dropped, and only those stay red.
_UNDRIVEN_RE = re.compile(r"Wire (\S+?)(?: \[\d+\])? is used but has no driver")
_SELLIST_RE = re.compile(r"^[^\s/]+/(\S+)$", re.M)

def _wire_key(n):
    """Flattened `top.\\a.b` / `top/\\a.b` / `\\a.b [3]` -> `a.b`."""
    n = n.strip()
    if n.startswith("\\"):
        n = n[1:]
    else:
        # `check` prefixes the module: `kmac_ss.\\gen.u.seed` -> after the first
        # `.\\`; a plain `kmac_ss.seed` -> after the first `.`
        i = n.find(".\\")
        if i >= 0:
            n = n[i + 2:]
        elif "." in n and not n.startswith("$"):
            n = n.split(".", 1)[1]
    return n

def classify_undriven(out):
    """(dropped, source_never_assigns) counts from a check log that ends with
    `select -list a:uhdm_src_lhs`."""
    out = out or ""
    listed = {_wire_key(m) for m in _SELLIST_RE.findall(out)}
    dropped = never = 0
    for m in _UNDRIVEN_RE.finditer(out):
        if _wire_key(m.group(1)) in listed:
            dropped += 1
        else:
            never += 1
    return dropped, never

def undriven_cell(dropped, never):
    if dropped == 0 and never == 0:
        return "✅ 0 undriven"
    if dropped == 0:
        return f"✅ 0 undriven ({never} never assigned in the source)"
    if never:
        return f"❌ {dropped} undriven (+{never} never assigned in the source)"
    return f"❌ {dropped} undriven"

def _flat_wrapper(w, mod, files):
    """Generate the flat shim for a module with UNPACKED-ARRAY ports and return
    (wrapper_path, top) -- or None when it has none.

    `output tl_h2d_t tl_d_o [N]` is flattened to one vector by every frontend,
    but for an ASCENDING dimension (`[N]` is `[0:N-1]`) read_slang puts element
    0 at the MSBs and read_uhdm at the LSBs (they agree for `[N-1:0]`), so the
    miter reported a pure convention as "differs" -- tlul_socket_1n / _m1, the
    two reg_top windows, VeeR's pmp / dec_pmp_ctl / dec_tlu_ctl in caliptra-ss
    -- and Verilator cannot connect the co-sim testbench's vector to an array
    port at all ("skip (sim build)").  The shim (gen_flat_wrapper.py) makes
    the element order explicit index arithmetic that both frontends read the
    same way, exactly like the hand-written pavona shims
    (test/pavona_tlul_equiv/wrappers/flat_tlul_socket_1n.sv), and instantiates
    the module with its default parameters under `.*`.
    """
    out = w / f"{mod}_flat.sv"
    rc, log = sh([sys.executable, str(HERE / "gen_flat_wrapper.py"),
                  "--module", mod, "--out", str(out), *files], timeout=120)
    (w / "flat.log").write_text(log or "")
    if rc != 0 or not out.exists():
        return None
    return str(out), f"{mod}_flat"



def _uhdm_only_cosim(w, m, top, cycles, ties, mem):
    """Co-simulate the read_uhdm netlist against the behavioural RTL with NO
    slang netlist.  netlist_cosim.py takes `--slang-il` as optional, so a
    module read_slang cannot read is still measurable on our side -- which is
    the point: the RTL is the reference, not the other frontend."""
    (w / "ren_uhdm.ys").write_text(
        f"read_rtlil uhdm_hier.il\nhierarchy -top {top}\nrename {top} {m}_uhdm\n"
        f"write_rtlil -readable {m}_uhdm.il\n")
    sh([str(Y), "-q", "ren_uhdm.ys"], cwd=w, timeout=600)
    cw = w / "cosim"
    cw.mkdir(exist_ok=True)
    (cw / "ties.json").write_text(json.dumps(ties))
    ccmd = [sys.executable, str(TEST / "netlist_cosim.py"), "--work", str(cw),
            "--uhdm-il", str(w / f"{m}_uhdm.il"),
            "--top", f"{m}_uhdm", "--rtl-top", top,
            "--srcs", str(w / "srcs.txt"), "--incs", str(w / "incs.txt"),
            "--cycles", str(cycles), "--ties", str(cw / "ties.json")]
    # COSIM_PROBE=1 asks for a VCD of the DUT subtree from every side, so
    # probe_diff.py can name the first INTERNAL signal that diverges instead
    # of only the output that shows it.  Off by default: the traces are large
    # and the nightly does not need them.
    if os.environ.get("COSIM_PROBE") == "1":
        ccmd.append("--probe")
    if mem:
        ccmd = ["bash", "-c", f"ulimit -Sv {mem}; exec \"$@\"", "--"] + [str(c) for c in ccmd]
    rc, out = sh(ccmd, cwd=w, timeout=3600)
    (cw / "cosim.log").write_text(out or "")
    mm = re.search(r"ADJUDICATION \d+ cycles: uhdm_vs_rtl=(\d+)", out or "")
    act = re.search(r"ACTIVITY (\d+) cycles", out or "")
    if mm:
        u = int(mm.group(1))
        a = f" ({cycles + 1} cycles, {act.group(1)} active)" if act else ""
        if "VERDICT RTL_INERT" in (out or ""):
            return "— (RTL outputs never change: nothing compared)"
        return ("✅ PASS" + a) if u == 0 else f"❌ {u} div"
    if "no outputs to compare" in (out or "") or "no clocks found" in (out or ""):
        return "— (comb/no clk)"
    if "NO_RUN" in (out or "") or "netlist generation FAILED" in (out or ""):
        return "skip (no run)"
    if "both simulators failed" in (out or "") or "build FAILED" in (out or ""):
        return "skip (sim build)"
    return "error"

def run_module(fam, cl, m, seq, tmo, want, incs, defines, cycles, do_cosim, survey,
               work_root, ties, force_bind=False):
    # The bound RETRY gets its own directory: it rebuilds srcs.txt and the
    # Surelog output for a DIFFERENT top, and when its verdict is discarded the
    # caller still has to read the UHDM built for its own top.  Sharing the
    # directory left hdmi's packet_picker reading the retry's elaboration and
    # failing with "Module `packet_picker_flat' not found".
    # --uhdm-only keeps a directory of its own too: it leaves out the
    # co-simulation wrappers, so its srcs.txt is not the sweep's, and sharing
    # the directory would make each of the two rebuild the other's UHDM.
    w = work_root / (f"{m}__bound" if force_bind else f"{m}__uhdm" if UHDM_ONLY else m)
    w.mkdir(parents=True, exist_ok=True)
    top = m
    files = cl.closure(m)
    # Surelog flags, needed here rather than at the read: the interface-port
    # wrapper may have to elaborate the bare module once to get its widths.
    inc_flags = [f"-I{EXT / d}" for d in incs]
    def_flags = [f"-D{d}" for d in defines]
    # "always_srcs": files (globs, relative to $EXT_IP_ROOT) prepended to
    # every closure -- packages a module reaches only through an included
    # .svh, which the identifier scan of .sv/.v roots cannot see
    # (caliptra-ss's caliptra_prim_ram_1p_pkg behind caliptra_prim_assert.svh).
    if files and ALWAYS_SRCS:
        files = [f for f in ALWAYS_SRCS if f not in files] + files
    if files and UNIT_IMPORTS:
        ui = w / "unit_imports.sv"
        ui.write_text("// $unit-scope imports the design's own filelists rely on "
                      "(manifest \"unit_imports\")\n" +
                      "".join(f"import {pkg}::*;\n" for pkg in UNIT_IMPORTS))
        last_pkg = max([i for i, f in enumerate(files) if cl.files.get(f)], default=-1)
        files = files[:last_pkg + 1] + [str(ui)] + files[last_pkg + 1:]
    if not files:
        return {"module": m, "formal": "elab-fail", "formal_raw": "elabfail",
                "check": "— (no elaboration)", "cosim": "—", "slang_cosim": "—",
                "note": "no source found"}
    if MAX_CLOSURE_BYTES > 0:
        cbytes = sum(os.path.getsize(f) for f in files if os.path.exists(f))
        if cbytes > MAX_CLOSURE_BYTES:
            return {"module": m,
                    "formal": f"skip (closure {cbytes / (1 << 20):.0f} MB of {len(files)} "
                              f"files > {MAX_CLOSURE_BYTES >> 20} MB cap)",
                    "formal_raw": "skip", "check": "— (not comparable)",
                    "cosim": "—", "slang_cosim": "—",
                    "note": "too big for a hosted runner; sweep it from a workstation"}
    bound = _bind_wrapper(w, fam, m, files, values_only=force_bind)
    if bound:
        files = _with_wrapper_packages(cl, files, bound[0]) + [bound[0]]
        top = bound[1]
        # The bound wrapper is ANSI and copies the DUT's port list, unpacked
        # array ports included (hdmi serializer's `tmds_internal [N-1:0]`), so
        # the flat shim chains onto it the same way it does onto a bare module;
        # without it the port-by-port testbench cannot connect the array
        # ("mismatch between port which is an array, and expression which is
        # not") and the row stays "skip (sim build)".
        flat = None if UHDM_ONLY else _flat_wrapper(w, top, files)
        if flat:
            files = files + [flat[0]]
            top = flat[1]
    else:
        # Surelog flags are needed by the wrapper step too (it may have to
        # elaborate the bare module once to get the interface widths).
        # An interface port at the top comes first: no other wrapper can bind
        # a module read_slang will not accept as a top level at all.
        ifcw = None if UHDM_ONLY else \
            _iface_port_wrapper(w, fam, m, files, def_flags, inc_flags,
                                sum(os.path.getsize(f) for f in files
                                    if os.path.exists(f)))
        cfgw = None if ifcw else _config_wrapper(w, fam, m, files)
        for pick in (ifcw, cfgw):
            if pick:
                # The generated wrapper names a package the module itself never
                # mentions (the interface's own `import axi_pkg::*;`, cvw's
                # `import cvw::*;`), so pull it into the closure.
                files = _with_wrapper_packages(cl, files, pick[0]) + [pick[0]]
                top = pick[1]
                break
        # The shim cannot chain onto a configuration wrapper: that wrapper
        # declares its ports NON-ANSI (the configuration include has to precede
        # them), and gen_flat_wrapper reads an ANSI port list.  So a module with
        # an unpacked-array port AND a configuration parameter still cannot be
        # co-simulated port-by-port ("Illegal input port connection
        # 'PMPCFG_ARRAY_REGW', mismatch between port which is an array" -- cvw's
        # mmu, rvvisynth).  Flattening an array port on the RTL side of the
        # testbench is the fix, and it belongs in netlist_cosim.py.
        flat = None if (ifcw or cfgw or UHDM_ONLY) else _flat_wrapper(w, m, files)
        if flat:
            files = files + [flat[0]]
            top = flat[1]
    # The closure is part of the UHDM's identity: a manifest that gains a
    # root (cvfpu's vendored T-Head fdsu, cv32e40p's bhv clock gate) changes
    # srcs.txt, and a surelog.uhdm built from the old list must not be
    # reused -- it was, and the new module stayed "Cannot find a module
    # definition" on the read_uhdm side while read_slang saw it.
    old_srcs = (w / "srcs.txt").read_text() if (w / "srcs.txt").exists() else None
    old_incs = (w / "incs.txt").read_text() if (w / "incs.txt").exists() else None
    (w / "srcs.txt").write_text("\n".join(files) + "\n")
    (w / "incs.txt").write_text("\n".join(str(EXT / d) for d in incs) + "\n")
    # (hoisted above the wrapper selection -- see there)
    uhdm = w / "slpp_all" / "surelog.uhdm"
    stale = (not uhdm.exists()) or S.stat().st_mtime > uhdm.stat().st_mtime \
        or old_srcs != (w / "srcs.txt").read_text() or old_incs != (w / "incs.txt").read_text() \
        or any(os.path.exists(f) and os.path.getmtime(f) > uhdm.stat().st_mtime for f in files)
    # Closure size drives three budgets below, and is needed whether or not the
    # UHDM has to be rebuilt.
    src_bytes = sum(os.path.getsize(f) for f in files if os.path.exists(f))
    if stale:
        for old in ("slpp_all",):
            subprocess.run(["rm", "-rf", str(w / old)])
        # `-d uhdm` only adds the TEXTUAL UHDM dump on stdout (the binary
        # slpp_all/surelog.uhdm comes from `-parse` alone).  That dump is the
        # debugging aid we want on a small module and a disk hazard on a big
        # one: XiangShan's XSTop (3.2 M lines) dumps 8.5 GB of text.  Keep it
        # only while the closure is small.
        dump = ["-d", "uhdm"] if text_dump_wanted() and src_bytes <= DUMP_LIMIT else []
        sh_log(_capped([str(S), "-parse", *SYNTH_FLAGS, *dump, *def_flags, *inc_flags,
                        "-top", top, *files], surelog=True),
               w / "surelog.log", cwd=w, timeout=_sl_timeout(src_bytes))
    # An EMPTY surelog.uhdm counts as no elaboration.  Surelog creates the
    # file before serialising into it, so a crash while WRITING the database
    # -- capnproto's `calloc(...): Cannot allocate memory` when the address
    # space runs out -- leaves a zero-byte file behind.  `exists()` alone was
    # therefore true, the row went on to read_uhdm, and capnproto aborted it
    # with "Premature EOF": the report blamed the READER ("read-fail (uhdm)
    # (read_uhdm failed)") for an out-of-memory elaboration.  That cost a
    # session's debugging on the RSD sweep, where it hit 56 rows at once.
    if not uhdm.exists() or uhdm.stat().st_size == 0:
        err = ""
        try:
            log = (w / "surelog.log").read_text()
            m2 = re.search(r"\[(?:FATAL|ERROR)\][^\n]*", log)
            err = m2.group(0)[:120] if m2 else ""
            # Surelog's own abort does not use the [FATAL]/[ERROR] tags.
            if not err:
                m3 = re.search(r"what\(\):[^\n]*", log)
                if m3:
                    err = "surelog aborted: " + m3.group(0)[8:112].strip()
                elif uhdm.exists():
                    err = "surelog wrote an empty UHDM database"
        except OSError:
            pass
        return {"module": m, "formal": "elab-fail", "formal_raw": "elabfail",
                "check": "— (no elaboration)", "cosim": "—", "slang_cosim": "—", "note": err}
    # --uhdm-only: the caller wants the elaborated design and the name of its
    # top, nothing else (test/checkrtl_regression.py runs its own checks on it).
    if UHDM_ONLY:
        return {"module": m, "top": top, "uhdm": str(uhdm), "formal": "read",
                "formal_raw": "read", "check": "—", "cosim": "—", "slang_cosim": "—",
                "uhdm_cached": not stale}
    # A module that is not elaboratable at its defaults gets ONE retry with the
    # manifest's parameter values bound (see _value_bind_possible): the sweep
    # is meant to compare two readers, and a row that says "read_slang cannot
    # read this" when the truth is "nobody can read this configuration" is a
    # report about our project setup, not about slang.
    def _retry_bound():
        if force_bind or not _value_bind_possible(fam, m, files):
            return None
        r = run_module(fam, cl, m, seq, tmo, want, incs, defines, cycles,
                       do_cosim, survey, work_root, ties, force_bind=True)
        if not r:
            return None
        if r.get("formal_raw") not in ("skip", "noref", "error", "elabfail"):
            return r
        # Still no reference -- but if the bound configuration fails for a
        # DIFFERENT reason, that reason is the honest one: it was measured on a
        # configuration the design actually permits.  hdmi's packet_picker read
        # as "value must be positive" (its own zero defaults) and with the
        # values bound says what it really is -- a blocking assignment after a
        # non-blocking one, which read_slang does not support.  An error inside
        # the GENERATED wrapper is our own bug, so that one is not promoted.
        if r.get("formal_raw") == "noref" and "_bound.sv" not in (r.get("note") or ""):
            return r
        return None

    slang_incs = " ".join(f"-I {shlex.quote(str(EXT / d))}" for d in incs)
    slang_defs = " ".join(f"-D{d}" for d in defines)
    srcs_q = " ".join(shlex.quote(f) for f in files)

    # --- reference FIRST.  Whether a valid reference exists decides how to read
    # everything after it.  These repos are swept module-by-module with each
    # module's DEFAULT parameters, and PULP-style RTL declares its struct ports
    # through type parameters:
    #
    #     parameter type axi_resp_t = logic,
    #     output axi_resp_t slv_resp_o,
    #     .req_o ( slv_resp_o.b_valid )
    #
    # With the default binding that is a member access on a 1-BIT LOGIC -- not
    # valid SystemVerilog.  read_slang says so ("invalid member access for type
    # 'axi_resp_t' (aka 'logic')"); read_uhdm folds the actual to a constant and
    # yosys only objects later at flatten ("driving constant bits").  Judging our
    # netlist against an elaboration that is not legal in the first place tells
    # us nothing, so such a module is SKIPPED, not failed: 17 of 108 axi rows
    # were being reported as read-failures purely for this reason.
    (w / "slang.ys").write_text(
        f"read_slang --ignore-assertions {SLANG_FLAGS} {slang_defs} {slang_incs} {srcs_q} --top {top}\n"
        f"hierarchy -check -top {top}\nwrite_rtlil -readable slang_hier.il\n")
    # NOT -q: the per-line slang diagnostics are what tell a default-parameter
    # elaboration failure apart from a slang limitation, and -q collapses them
    # to a bare "Design elaboration failed".
    rc2, out2 = sh(_capped([str(Y), "slang.ys"]), cwd=w, timeout=600)
    (w / "slang.log").write_text(out2 or "")
    slang_ok = rc2 == 0 and (w / "slang_hier.il").exists()
    if not slang_ok:
        serr_txt = slang_failure_reason(out2 or "")
        if _defaults_unelaboratable(files, m, out2 or ""):
            return _retry_bound() or {
                    "module": m, "formal": "skip (defaults don't elaborate)",
                    "formal_raw": "skip", "check": "— (not comparable)",
                    "cosim": "—", "slang_cosim": "—",
                    "note": serr_txt[:220]}
        # A module read_slang cannot read has no FORMAL reference -- but the
        # behavioural RTL is still there, and neither the undriven check nor
        # the Verilator co-sim needs slang at all.  Returning here measured
        # NOTHING on 349 rows across the families, and those rows are where
        # the interesting designs are: an interface port at the top,
        # $readmemh, a package slang cannot resolve.  Carry on with the
        # read_uhdm side and report it; only the miter and the slang co-sim
        # are skipped.
        retried = _retry_bound()
        if retried:
            return retried
        noref_note = serr_txt[:220]
    else:
        noref_note = None

    # --- survey / opt-check: read_uhdm, hierarchy -check, flatten, check
    # `flatten` is what makes `check` see the whole cone at once, but a
    # generated whole-core top (XiangShan's XSTop: 1980 modules, 6.5 M cells)
    # cannot be flattened in any sane amount of memory.  Above the limit run
    # `check` HIERARCHICALLY: it then reports per module, where an input port
    # counts as a driver -- still exactly the granularity an undriven net is
    # found at, since `hierarchy -top` has already pruned unreachable modules.
    flat = "flatten\n" if src_bytes <= FLATTEN_LIMIT else ""
    (w / "check.ys").write_text(
        f"read_uhdm slpp_all/surelog.uhdm\nhierarchy -check -top {top}\n"
        f"write_rtlil -readable uhdm_hier.il\nproc\n{flat}opt_clean\nstat\ncheck\n"
        f"select -list a:uhdm_src_lhs\n")
    rc, out = sh(_capped([str(Y), "-q", "-m", str(P), "check.ys"]), cwd=w,
                 timeout=_sl_timeout(src_bytes))
    (w / "check.log").write_text(out or "")
    if rc != 0 or not (w / "uhdm_hier.il").exists():
        err = re.search(r"ERROR:[^\n]*", out or "")
        # read_uhdm refuses an instance of a module nobody defined and lists
        # the modules on the lines after the ERROR: name them in the row --
        # this is a hole in the closure the sweep hands the tools, not a
        # netlist anyone produced (it used to score "✅ 0 undriven").
        und = re.search(r"that ha(?:s|ve) no definition[^\n]*\n((?:  \S+ \(\d+ instances?\)\n)+)", out or "")
        if und:
            mods = re.findall(r"  (\S+) \(", und.group(1))
            return {"module": m, "formal": "⛔ undefined module" + ("s" if len(mods) > 1 else ""),
                    "formal_raw": "error", "check": "—", "cosim": "—", "slang_cosim": "—",
                    "note": "read_uhdm refused: no definition for " + ", ".join(mods[:6])}
        return {"module": m, "formal": "read-fail (uhdm)", "formal_raw": "error",
                "check": "—", "cosim": "—", "slang_cosim": "—",
                "note": (err.group(0)[:220] if err else "read_uhdm failed")}
    # A degenerate port means the module's own defaults are not a legal
    # configuration -- skip it like the other default-parameter cases rather
    # than reporting its undriven bits as a frontend defect.
    degen = (_degenerate_ports(w / "uhdm_hier.il", f"{top}") or
             _degenerate_ports(w / "slang_hier.il", f"{top}"))
    if degen:
        return _retry_bound() or {
                "module": m, "formal": "skip (defaults degenerate)",
                "formal_raw": "skip", "check": "— (not comparable)",
                "cosim": "—", "slang_cosim": "—",
                "note": f"port {degen[0]} has a negative range (parameter 0 by default)"}
    dropped, never = classify_undriven(out or "")
    undriven = dropped + never
    cells = re.search(r"Number of cells:\s*(\d+)", out or "")
    check = undriven_cell(dropped, never)
    # A module whose manifest entry asks only for "read" stops here, as does a
    # --survey run: that is how a whole-core top is swept, where the question
    # is "does it elaborate and is every net driven", not "is a 6.5 M-cell SAT
    # miter satisfiable".
    if survey or want == "read":
        return {"module": m, "formal": "read OK", "formal_raw": "read",
                "check": check, "cosim": "—", "slang_cosim": "—",
                "note": f"{cells.group(1)} cells" if cells else ""}
    if noref_note is not None:
        row = {"module": m, "formal": "no reference (read_slang fails)",
               "formal_raw": "noref", "check": check, "cosim": "—",
               "slang_cosim": "— (read_slang cannot read it)",
               "note": noref_note}
        if do_cosim and cycles > 0:
            row["cosim"] = _uhdm_only_cosim(w, m, top, cycles, ties,
                                            os.environ.get("MEM_LIMIT_KB"))
        return row

    # --- miter
    (w / "miter.ys").write_text(f"""read_rtlil uhdm_hier.il
hierarchy -top {top}
flatten; proc; opt_clean; setundef -init -zero; tribuf -formal; opt; memory_dff; opt_clean; memory_share; memory_collect; memory_map; setundef -undriven -init -zero; opt; async2sync; delete t:$check t:$assert t:$assume t:$print t:$scopeinfo
rename {top} gold; design -stash gold
read_rtlil slang_hier.il
hierarchy -top {top}
flatten; proc; opt_clean; setundef -init -zero; tribuf -formal; opt; memory_dff; opt_clean; memory_share; memory_collect; memory_map; setundef -undriven -init -zero; opt; async2sync; delete t:$check t:$assert t:$assume t:$print t:$scopeinfo
rename {top} gate; design -stash gate
design -copy-from gold -as gold gold
design -copy-from gate -as gate gate
miter -equiv -flatten -make_assert gold gate miter
hierarchy -top miter
sat -verify -prove-asserts -seq {seq} -set-init-zero miter
""")
    mem = os.environ.get("MEM_LIMIT_KB")
    cmd = ["timeout", str(tmo), str(Y), "miter.ys"]
    if mem:
        cmd = ["bash", "-c", f"ulimit -v {mem}; exec \"$@\"", "--"] + cmd
    rc3, out3 = sh(cmd, cwd=w, timeout=tmo + 60)
    (w / "miter.log").write_text(out3 or "")
    if "no model found: SUCCESS" in (out3 or ""):
        got = "proven"
    elif "model found: FAIL" in (out3 or ""):
        got = "cex"
    elif rc3 == 124 or "TIMEOUT" in (out3 or ""):
        got = "timeout"
    elif rc3 in (134, 137, -6, -9) or "bad_alloc" in (out3 or "") or "OutOfMemory" in (out3 or ""):
        got = "memlimit"
    else:
        got = "error"
    label = {"proven": "✅ equivalent", "cex": "❌ differs", "timeout": "❓ SAT timeout",
             "memlimit": "❓ SAT over memory cap", "error": "error"}
    row = {"module": m, "formal": label[got], "formal_raw": got, "check": check,
           "cosim": "—", "slang_cosim": "—", "want": want}
    # A miter that ended in neither a verdict nor a budget stop is an `error`
    # row -- and until now one with NO note, so xiangshan-core-full's seven
    # DataStorage / GatedSplittedSRAM rows said `error` and nothing else, in
    # the report and in the shard JSON alike.  Carry the last ERROR line (or
    # the last line yosys printed) so the row says what went wrong.
    if got == "error":
        err = [l for l in (out3 or "").splitlines() if "ERROR" in l or "Assert" in l]
        last = (err[-1] if err else ((out3 or "").strip().splitlines() or [""])[-1])
        row["note"] = (last.strip()[:220] if last else f"miter exit {rc3}, no verdict")
    # --- co-sim
    if do_cosim and cycles > 0:
        for tag in ("uhdm", "slang"):
            (w / f"ren_{tag}.ys").write_text(
                f"read_rtlil {tag}_hier.il\nhierarchy -top {top}\nrename {top} {m}_{tag}\n"
                f"write_rtlil -readable {m}_{tag}.il\n")
            sh([str(Y), "-q", f"ren_{tag}.ys"], cwd=w, timeout=600)
        cw = w / "cosim"
        cw.mkdir(exist_ok=True)
        (cw / "ties.json").write_text(json.dumps(ties))
        ccmd = [sys.executable, str(TEST / "netlist_cosim.py"), "--work", str(cw),
                "--uhdm-il", str(w / f"{m}_uhdm.il"), "--slang-il", str(w / f"{m}_slang.il"),
                "--top", f"{m}_uhdm", "--rtl-top", top,
                "--srcs", str(w / "srcs.txt"), "--incs", str(w / "incs.txt"),
                "--cycles", str(cycles), "--ties", str(cw / "ties.json")]
        # COSIM_PROBE=1 asks for a VCD of the DUT subtree from every side, so
        # probe_diff.py can name the first INTERNAL signal that diverges instead
        # of only the output that shows it.  Off by default: the traces are large
        # and the nightly does not need them.
        if os.environ.get("COSIM_PROBE") == "1":
            ccmd.append("--probe")
        if mem:
            ccmd = ["bash", "-c", f"ulimit -Sv {mem}; exec \"$@\"", "--"] + [str(c) for c in ccmd]
        rc4, out4 = sh(ccmd, cwd=w, timeout=3600)
        (cw / "cosim.log").write_text(out4 or "")
        # `slang_vs_rtl=-1` means the slang side was ABSENT (its netlist could
        # not be lowered in time), not that it matched.  The old `(\d+)` could
        # not match the minus sign, so a perfectly good uhdm-vs-RTL
        # measurement was discarded as `error` -- RSD FPExecutionStage never
        # reported a divergence count on this machine for that reason alone.
        mm = re.search(r"ADJUDICATION \d+ cycles: uhdm_vs_rtl=(\d+) slang_vs_rtl=(-?\d+)", out4 or "")
        act = re.search(r"ACTIVITY (\d+) cycles", out4 or "")
        if mm:
            u, sl = int(mm.group(1)), int(mm.group(2))
            a = f" ({cycles + 1} cycles, {act.group(1)} active)" if act else ""
            if "VERDICT RTL_INERT" in (out4 or ""):
                # The RTL side moved nothing (body under `ifndef VERILATOR`,
                # hdl-util/hdmi serializer): no oracle, not a divergence.
                row["cosim"] = "— (RTL outputs never change: nothing compared)"
            else:
                row["cosim"] = ("✅ PASS" + a) if u == 0 else (
                    f"⚠ shared div (uhdm={u}, slang={sl})" if sl > 0 else
                    f"❌ {u} div (slang n/a)" if sl < 0 else f"❌ {u} div (slang clean)")
            row["slang_cosim"] = ("— (netlist not lowerable here)" if sl < 0
                                  else "— (RTL outputs never change: nothing compared)"
                                  if "VERDICT RTL_INERT" in (out4 or "")
                                  else "✅ PASS" if sl == 0 else f"❌ {sl} div")
        elif "no outputs to compare" in (out4 or "") or "no clocks found" in (out4 or ""):
            row["cosim"] = "— (comb/no clk)"
        elif "NO_RUN" in (out4 or "") or "netlist generation FAILED" in (out4 or ""):
            row["cosim"] = "skip (no run)"
        elif "both simulators failed" in (out4 or "") or "build FAILED" in (out4 or ""):
            row["cosim"] = "skip (sim build)"
        else:
            row["cosim"] = "error" if rc4 else "skip"
        # The SLANG side alone failing must not cost us OUR measurement: the
        # RTL is the reference, not the other frontend (same reasoning as
        # _uhdm_only_cosim's docstring).  RSD FPExecutionStage burned three
        # runs of 60-75 min each and reported `error` every time -- its
        # read_slang netlist is ~12x ours and the slang Verilator build times
        # out -- so the row never produced a divergence count at all, on a
        # module that CI measures at 156.  Retry uhdm-vs-RTL when the slang
        # build is what broke and ours did not.
        if (row["cosim"] in ("error", "skip", "skip (sim build)") and
                re.search(r"slang (Verilator build FAILED|netlist generation FAILED)",
                          out4 or "") and
                not re.search(r"uhdm (Verilator build FAILED|netlist generation FAILED)",
                              out4 or "")):
            alt = _uhdm_only_cosim(w, m, top, cycles, ties, mem)
            if alt not in ("error", "skip", "skip (sim build)"):
                row["cosim"] = alt
                row["slang_cosim"] = "— (slang netlist unbuildable here)"
                row["note"] = ((row.get("note") or "") +
                               " co-sim measured uhdm-vs-RTL only: the read_slang"
                               " netlist did not build").strip()
    # A BOUNDED proof next to a uhdm-only co-sim divergence is not a
    # contradiction and must not read like one: the miter explores `seq`
    # cycles from reset, and a divergence deeper than that is simply out of
    # its reach.  RSD DCacheMissHandler printed `✅ equivalent` beside
    # `❌ 272 div (slang clean)` -- its first divergence is at cycle 29, and
    # the SAME miter re-run with `-seq 40` reports `model found: FAIL`.  Say
    # the depth on the row so the next reader does not chase a harness bug.
    if row.get("formal_raw") == "proven" and isinstance(row.get("cosim"), str) \
       and "div (slang clean)" in row["cosim"]:
        row["formal"] = f"✅ equivalent (only to seq {seq}; co-sim diverges deeper)"
    return row


def _strip_comments(t):
    """Blank out // and /* */ comments, preserving every byte position (so a
    later scan of the ORIGINAL text still lines up) -- newlines are kept."""
    out = list(t)
    i, n = 0, len(t)
    while i < n:
        c = t[i]
        if c == '"':
            i += 1
            while i < n and t[i] != '"':
                i += 2 if t[i] == '\\' else 1
            i += 1
        elif c == '/' and i + 1 < n and t[i + 1] == '/':
            while i < n and t[i] != '\n':
                out[i] = ' '
                i += 1
        elif c == '/' and i + 1 < n and t[i + 1] == '*':
            while i + 1 < n and not (t[i] == '*' and t[i + 1] == '/'):
                if t[i] != '\n':
                    out[i] = ' '
                i += 1
            if i + 1 < n:
                out[i] = out[i + 1] = ' '
            i += 2
        else:
            i += 1
    return "".join(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("family")
    ap.add_argument("modules", nargs="*")
    ap.add_argument("--filter")
    ap.add_argument("--jobs", type=int, default=2)
    ap.add_argument("--cycles", type=int, default=300)
    ap.add_argument("--no-cosim", action="store_true")
    ap.add_argument("--survey", action="store_true")
    ap.add_argument("--out", type=Path)
    ap.add_argument("--uhdm-only", action="store_true",
                    help="only build each module's UHDM database (closure, wrappers, Surelog); "
                         "the row carries the name of the top to give to hierarchy")
    ap.add_argument("--list", action="store_true", help="print the module list and exit")
    ap.add_argument("--closure", action="store_true",
                    help="print each module's source closure (files, bytes) and exit -- "
                         "the measurement that shows whether a row can be elaborated at all")
    # Intermixed: a sharded caller may put the module names after the options.
    args = ap.parse_intermixed_args()
    man = json.loads((HERE / f"{args.family}.json").read_text())
    work_root = TEST / "ext_ip" / "work" / args.family
    work_root.mkdir(parents=True, exist_ok=True)
    # "harness_roots": extra source roots that live with the harness
    # (relative to test/ext_ip), scanned FIRST so a stand-in there defines a
    # name before the checkout's copy does.
    cl = Closure([str(HERE / r) for r in man.get("harness_roots", [])] + man["roots"],
                 exclude_srcs=man.get("exclude_srcs", []))
    excl = [re.compile(x) for x in man.get("exclude", [])]
    global MAX_CLOSURE_BYTES, ALWAYS_SRCS, SLANG_FLAGS, UNIT_IMPORTS, DUMP_LIMIT
    if "dump_limit_mb" in man:
        DUMP_LIMIT = int(float(man["dump_limit_mb"]) * (1 << 20))
    UNIT_IMPORTS = list(man.get("unit_imports", []))
    SLANG_FLAGS = " ".join(man.get("slang_flags", []))
    global READ_TIMEOUT, UHDM_ONLY
    UHDM_ONLY = args.uhdm_only
    READ_TIMEOUT = int(man.get("read_timeout", 0))
    MAX_CLOSURE_BYTES = int(float(man.get("max_closure_mb", 0)) * (1 << 20))
    # "exclude_srcs" applies to always_srcs too, not just the roots: a family
    # that supplies a harness stand-in for one file of a GLOBBED library has to
    # drop the checkout's copy, or both are compiled and the modules collide.
    # nvdla globs vmod/vlibs/*.v (50 files) and needs 5 of them replaced, which
    # an explicit list of the other 45 would express badly.
    _esrc = [re.compile(x) for x in man.get("exclude_srcs", [])]
    ALWAYS_SRCS = sorted({f for g in man.get("always_srcs", [])
                          for f in glob.glob(str(EXT / g), recursive=True)
                          if os.path.isfile(f) and not any(x.search(f) for x in _esrc)})
    # A macro header used WITHOUT being included -- caliptra-ss's adc.sv and
    # ast.sv write `ASSERT(...) with no `include "prim_assert.sv"` anywhere, and
    # its i3c files use `I3C_ASSERT the same way -- only resolves if the header
    # is compiled as a source ahead of them (the family reads --single-unit).
    ALWAYS_SRCS = [str(HERE / f) for f in man.get("harness_srcs", [])] + ALWAYS_SRCS
    # A header the REPOSITORY does not ship: caliptra-ss vendored 14 OpenTitan
    # files that `include "prim_assert.sv"` without vendoring the header, so
    # both readers were handed an incomplete project (read_slang stopped at the
    # missing include; Surelog carried on with every `ASSERT* unresolved and
    # said nothing).  These directories live with the harness, not in the
    # checkout, and go on the include path of BOTH readers.
    incdirs = list(man.get("incdirs", [])) + \
        [str(HERE / d) for d in man.get("harness_incdirs", [])]
    if man.get("modules") == "auto":
        pref = man.get("only_prefix")
        # "sweep_paths": sweep only the modules DEFINED under these prefixes
        # (relative to $EXT_IP_ROOT); the roots outside them stay available
        # to the closures.  caliptra-ss vendors caliptra-rtl and i3c-core as
        # submodules: its own RTL needs them to elaborate, but the Caliptra
        # core has its own chip sweep and would otherwise be counted twice.
        sp = [str(EXT / d) for d in man.get("sweep_paths", [])]
        mods = [{"name": n} for n in sorted(cl.mod_files)
                if n not in cl.iface_defs
                and not any(x.search(n) for x in excl)
                and (not pref or n.startswith(pref))
                and (not sp or any(cl.mod_files[n].startswith(d) for d in sp))]
        ov = man.get("overrides", {})
        mods = [{**x, **ov.get(x["name"], {})} for x in mods]
    else:
        mods = man["modules"]
    if args.modules:
        mods = [x for x in mods if x["name"] in set(args.modules)]
    if args.filter:
        mods = [x for x in mods if re.search(args.filter, x["name"])]
    if args.list:
        print("\n".join(x["name"] for x in mods))
        return
    if args.closure:
        # Surelog's peak memory tracks the SOURCE CLOSURE, not the module: the
        # whole closure is compiled and serialised whatever the top is.  Print
        # it so a row that cannot elaborate under the sweep's address-space cap
        # can be told from a module that is genuinely unreadable.
        tf = tb = 0
        for x in mods:
            files = cl.closure(x["name"])
            files = files[0] if isinstance(files, tuple) else files
            nb = sum(os.path.getsize(f) for f in files if os.path.isfile(f))
            tf += len(files); tb += nb
            print("%-40s %4d files %9d bytes" % (x["name"], len(files), nb))
        if len(mods) > 1:
            print("%-40s %4d files %9d bytes (summed over %d modules)"
                  % ("TOTAL", tf, tb, len(mods)))
        return
    seq0, tmo0, want0 = man.get("seq", 4), man.get("timeout", 300), man.get("want", "proven")
    ties = man.get("ties", {})
    print(f"# ext_ip {args.family}: {len(mods)} module(s), roots {man['roots']}", flush=True)

    def one(x):
        t0 = time.time()
        r = run_module(args.family, cl, x["name"], x.get("seq", seq0), x.get("timeout", tmo0),
                       x.get("want", want0), incdirs, man.get("defines", ["SYNTHESIS"]),
                       args.cycles, not args.no_cosim, args.survey, work_root, ties)
        want = x.get("want", want0)
        # skip / noref are "not comparable", not failures: mark them ⏭ so the
        # eye does not read a harness limitation as a frontend defect.
        if r.get("formal_raw") in ("skip", "noref"):
            ico = "⏭"
        else:
            ico = "✅" if r.get("formal_raw") in ("proven", "read") else ("‼" if r.get("formal_raw") == "elabfail" else "❌")
        if r.get("formal_raw") == want:
            ico = "✅"
        if x.get("note") and not r.get("note"):
            r["note"] = x["note"]
        # A co-sim divergence the campaign ADJUDICATED as stimulus the RTL
        # never defines (an enum input driven to an encoding its `unique case`
        # does not list, an FSM state input outside the state list): the
        # module keeps its verdict, rendered the way core_sweep renders a
        # local sim_equiv_analyzed entry, so sweep_table counts it as
        # adjudicated instead of as a reader defect.  Opt-in per module.
        if x.get("cosim") == "artefact":
            # The `(slang clean)` suffix is only present when there IS a slang
            # reference, and a row with NO reference at all is precisely the
            # one that most needs a manual adjudication -- read_slang refuses
            # OpenC910's axi2ahb for its `assign #1` delays, so the row could
            # never be adjudicated by the automatic route and the suffix-only
            # pattern silently declined the override.  Accept both forms.
            # `(slang n/a)` is the no-ORACLE spelling (read_slang read the
            # module but its netlist would not lower for Verilator) and
            # `(slang clean)` the oracle-is-clean one; a bare `N div` has no
            # suffix at all.  All three can need a manual adjudication, and the
            # 27 NVDLA DMA/FIFO rows are all `(slang n/a)`.
            ma = re.match(r"❌ (\d+) div(?: \(slang (?:clean|n/a)\))?$", r.get("cosim") or "")
            if ma:
                r["cosim"] = f"⚠ artefact ({ma.group(1)} div, adjudicated)"
        print(f"  {ico} {r['module']:<34} {r['formal']:<28} {r['check']:<16} {r['cosim']:<32} "
              f"{r.get('note','')[:60]}  [{time.time() - t0:.0f}s]", flush=True)
        return r
    with cf.ThreadPoolExecutor(max_workers=max(1, args.jobs)) as ex:
        rows = list(ex.map(one, mods))
    rows.sort(key=lambda r: r["module"])
    n = len(rows)
    # Rows with no valid reference are NOT COMPARABLE and are excluded from the
    # denominator: `skip` is a module whose own default parameters do not give a
    # legal elaboration (see _defaults_unelaboratable), `noref` is one read_slang
    # cannot read for its own reasons.  Counting either as a failure made the
    # family score a measure of the harness rather than of the frontend -- axi
    # read as 8/108 while 99 of those rows had no reference at all.
    skipped = sum(1 for r in rows if r.get("formal_raw") == "skip")
    noref = sum(1 for r in rows if r.get("formal_raw") == "noref")
    comparable = [r for r in rows if r.get("formal_raw") not in ("skip", "noref")]
    nc = len(comparable)
    prov = sum(1 for r in comparable if r.get("formal_raw") == "proven")
    read = sum(1 for r in comparable
               if r.get("formal_raw") in ("proven", "cex", "timeout", "memlimit", "read"))
    den = nc if nc else 1
    print(f"{args.family.upper()} equivalence: {prov}/{nc} proven, {read}/{nc} elaborate "
          f"({sum(1 for r in comparable if r.get('formal_raw') == 'elabfail')} elab-fail, "
          f"{sum(1 for r in comparable if r.get('formal_raw') == 'error')} error"
          f"{f'; {skipped} skipped (default params), {noref} no reference — excluded of {n}' if (skipped or noref) else ''})")
    out = args.out or (work_root / "rows.json")
    out.write_text(json.dumps(rows, indent=1))


if __name__ == "__main__":
    main()
