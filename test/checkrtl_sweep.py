#!/usr/bin/env python3
"""Run the checkrtl plugin over every test design in this repository.

For each test directory (one with dut.sv, dut.v or a project.f filelist, under
test/ or test/sv_tests/):

  1. surelog -parse ...            -> UHDM, written under <out>/work/<test>/
  2. yosys: read_uhdm; hierarchy -check; checkrtl -json; check;
            flatten; proc; check   (a second opinion on loops)
  3. every checkrtl finding is cross-checked against the design's RTL source

Nothing is written into the test directories.

The RTL cross-check is a text heuristic, meant to rank findings for a human,
not to prove them.  For the identifier a finding names, it looks in the test's
source files (comments stripped) for

  src_refs       how many times the identifier appears as a whole word
  src_assigned   whether it appears as an assignment target
                 (`x = ...`, `x <= ...`, `x[i] <= ...`)

and gives each finding a verdict:

  undriven
    confirmed      the source never assigns the identifier
    partial        assigned in the source, but the finding covers only part of
                   the wire: the source may assign only some bits
    suspect        assigned in the source and the whole wire is reported:
                   either the reader dropped a driver or checkrtl is wrong
  initonly
    confirmed      the source has an `initial` block
  unused
    confirmed      the identifier appears once (its declaration), or the
                   finding is a port / a slice
    suspect        the whole wire is reported but the source names it more
                   than once outside assignment targets
    loop variable  the identifier is a `for` loop variable or a genvar: the
                   frontend evaluates it, so nothing reads the wire it leaves
    generated      the wire has a private (`$`) name: created by the reader

The sweep checks itself.  Every test directory has a checkrtl.expected: the
report checkrtl prints for the design (its clocks and resets, every
violation, the counts).  With --strict a test whose report differs fails.
When that happens, look at the difference (<out>/deviations.txt): if the new
report is right, record it with --update-expected; if not, fix the code.

Yosys's own `check` runs on the same netlist as a second opinion.  The sweep
records the undriven wires only one of the two reports.  Two differences are
expected: `check` does not count a `switch` signal as a use, and checkrtl
leaves out an undriven wire that only feeds unused logic.

Usage:
  python3 checkrtl_sweep.py --jobs 16 --out ../build/checkrtl_sweep
  python3 checkrtl_sweep.py --tests simple_counter cs_registers
  python3 checkrtl_sweep.py --report-only          # re-read an earlier run
  python3 checkrtl_sweep.py --strict               # what CI runs: see --help

Writes, under <out>:
  results.tsv      one line per test: status, sizes, finding counts, times
  findings.jsonl   one JSON object per finding, with the cross-check fields
  summary.txt      the totals printed at the end
  work/<test>/     surelog log, yosys log, checkrtl.json for each test
"""
import argparse
import collections
import concurrent.futures as cf
import difflib
import json
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SURELOG = os.path.join(ROOT, "build/third_party/Surelog/bin/surelog")
YOSYS = os.path.join(ROOT, "out/current/bin/yosys")
UHDM_PLUGIN = os.path.join(ROOT, "build/uhdm2rtlil.so")
CHECKRTL_PLUGIN = os.path.join(ROOT, "build/checkrtl.so")

# Same flags as test_uhdm_workflow.sh.
SURELOG_FLAGS = ["-parse", "-nobuiltin", "-nocache", "-DSYNTHESIS", "-filterprotected", "-d", "uhdm"]


# --------------------------------------------------------------------------
# Test discovery (mirrors run_all_tests.sh and project_files.sh)
# --------------------------------------------------------------------------
def read_skipped():
    skipped = set()
    path = os.path.join(HERE, "skipped_tests.txt")
    if os.path.exists(path):
        for line in open(path):
            line = line.split("#")[0].strip()
            if line:
                skipped.add(line)
    return skipped


def discover(with_sv_tests):
    skipped = read_skipped()
    tests = []
    roots = [""] + (["sv_tests"] if with_sv_tests else [])
    for sub in roots:
        base = os.path.join(HERE, sub)
        if not os.path.isdir(base):
            continue
        for name in sorted(os.listdir(base)):
            rel = os.path.join(sub, name) if sub else name
            path = os.path.join(HERE, rel)
            if rel in ("run", "sv_tests") or rel in skipped or not os.path.isdir(path):
                continue
            if any(os.path.exists(os.path.join(path, f)) for f in ("dut.sv", "dut.v", "project.f")):
                tests.append(rel)
    return tests


def project(test_dir):
    """Sources, top, surelog flags, language flag, formal flag and black-box
    library models (`# lib:`) of a test."""
    srcs, top, flags, lang, formal, libs = [], "", [], "", "", []
    pf = os.path.join(test_dir, "project.f")
    if os.path.exists(pf):
        for raw in open(pf, errors="replace"):
            line = raw.rstrip("\r\n")
            if not line.strip():
                continue
            m = re.match(r"\s*#\s*([a-z]+)\s*:\s*(.*)$", line)
            if m:
                key, val = m.group(1), m.group(2).strip()
                if key == "top":
                    top = val
                elif key == "surelog":
                    flags = val.split()
                elif key == "lang":
                    lang = val
                elif key == "formal":
                    formal = val
                elif key == "lib":
                    libs = val.split()
                continue
            if line.lstrip().startswith("#"):
                continue
            srcs += line.split()
    if not srcs:
        for cand in ("dut.sv", "dut.v"):
            if os.path.exists(os.path.join(test_dir, cand)):
                srcs = [cand]
                break
    if any(s.endswith(".sv") for s in srcs):
        lang = "-sv"
    return srcs, top, flags, lang, formal, libs


# --------------------------------------------------------------------------
# RTL cross-check
# --------------------------------------------------------------------------
_COMMENT = re.compile(r"//[^\n]*|/\*.*?\*/", re.S)
_source_cache = {}


def source_text(test_dir, srcs):
    key = (test_dir, tuple(srcs))
    if key not in _source_cache:
        text = ""
        for src in srcs:
            path = os.path.join(test_dir, src)
            if os.path.isfile(path):
                try:
                    text += open(path, errors="replace").read() + "\n"
                except OSError:
                    pass
        _source_cache[key] = _COMMENT.sub(" ", text)
    return _source_cache[key]


def leaf_identifier(wire):
    """`gen[2].u.sig` -> `sig`, `mem[3][1]` -> `mem`."""
    name = wire.split(".")[-1]
    return re.sub(r"(\[[^\]]*\])+$", "", name)


def cross_check(finding, text):
    if "lo" not in finding:
        # A finding on no signal (it names an object, e.g. a pin): nothing
        # to look up in the source.
        finding.update(ident=finding.get("object", ""), src_refs=0, src_assigned=False, verdict="")
        return
    ident = leaf_identifier(finding.get("array") or finding.get("wire") or finding.get("object", ""))
    refs, assigned, word = 0, False, None
    if re.fullmatch(r"[A-Za-z_][A-Za-z0-9_$]*", ident):
        word = r"(?<![A-Za-z0-9_$])" + re.escape(ident) + r"(?![A-Za-z0-9_$])"
        refs = len(re.findall(word, text))
        # x = ..., x <= ..., x[i][j] <= ..., x.f = ...   (not ==, not a port connection)
        assigned = re.search(word + r"\s*(?:\[[^\]]*\]\s*|\.\w+\s*)*(?:<=|=(?!=))", text) is not None
    whole = finding["lo"] == 0 and finding["hi"] == finding["width"] - 1
    # for (int i = ...), for (i = ...), genvar i: evaluated at elaboration.
    loop_var = refs > 0 and re.search(r"\bfor\s*\(\s*(?:(?:int|integer|genvar|bit|logic|reg|byte|shortint|longint)\b[^;=]*?)?"
                                      + word + r"\s*=|\bgenvar\b[^;]*" + word, text) is not None
    if finding["rule"] == "combloop":
        verdict = "see yosys_loops"  # judged per test, against yosys `check`
    elif finding["rule"] == "multidriven":
        verdict = "see yosys_multi"
    elif finding["rule"] not in ("undriven", "unused"):
        verdict = "no oracle"  # nothing in yosys to compare this rule with
    elif finding["rule"] == "initonly":
        verdict = "confirmed" if assigned or re.search(r"\binitial\b", text) else "suspect"
    elif finding["rule"] == "undriven":
        lhs_attr = "uhdm_src_lhs" in finding["attrs"]
        if not assigned and not lhs_attr:
            verdict = "confirmed"
        elif not whole:
            verdict = "partial"
        else:
            verdict = "suspect"
    else:
        if not finding["public"] or "$func$" in finding["wire"]:
            verdict = "generated"
        elif loop_var:
            verdict = "loop variable"
        elif finding["port"] or not whole or refs <= 1:
            verdict = "confirmed"
        else:
            # An assignment target is a mention, not a use.
            targets = len(re.findall(word + r"\s*(?:\[[^\]]*\]\s*|\.\w+\s*)*(?:<=|=(?!=))", text)) if refs else 0
            verdict = "suspect" if refs - targets > 1 else "confirmed"
    finding["ident"] = ident
    finding["src_refs"] = refs
    finding["src_assigned"] = assigned
    finding["whole_wire"] = whole
    finding["verdict"] = verdict


# --------------------------------------------------------------------------
# One test
# --------------------------------------------------------------------------
_CHECK_UNDRIVEN = re.compile(r"Warning: Wire (\S+?)\.(\S+)(?: \[\d+\])? is used but has no driver")


_REPORT = re.compile(r"^==== checkrtl report ====\n.*?^==== end of checkrtl report ====\n", re.S | re.M)


def normalized_report(log_text):
    """The report in a yosys log, without what changes from one build or
    machine to the next: the numbers a frontend puts in the names it makes up
    (`$auto$...$12`), source line numbers of the frontend itself, and the
    path of the checkout."""
    m = _REPORT.search(log_text)
    if not m:
        return ""
    text = m.group(0).replace(ROOT + "/", "")
    text = re.sub(r"\$[0-9]+", "$N", text)
    text = re.sub(r"\.(cpp|cc|h):[0-9]+:", r".\1:", text)
    return without_clean_list(text)


_CLEAN_LIST = re.compile(r"^  no violation of:.*?(?=^==== end of checkrtl report ====)", re.S | re.M)


def without_clean_list(report):
    """The report without the list of the rules that found nothing ("no
    violation of: ..."): every new rule would otherwise change every report.
    An expected file recorded before a rule existed still has the list; it is
    not compared."""
    return _CLEAN_LIST.sub("", report)


EXPECTED_NAME = "checkrtl.expected"


def compare_reports(out, tests, update):
    """Compares the report of every test that ran with the test's
    checkrtl.expected.  Returns the list of differences; with `update`,
    rewrites the expected files instead and returns the tests it changed."""
    changed = []
    for test in tests:
        actual_path = os.path.join(out, "work", test, "checkrtl.report")
        if not os.path.exists(actual_path):
            continue
        actual = open(actual_path).read()
        if not actual:
            continue  # checkrtl did not get to its report: reported as a failure of the test
        expected_path = os.path.join(HERE, test, EXPECTED_NAME)
        expected = open(expected_path).read() if os.path.exists(expected_path) else None
        if expected is not None and without_clean_list(actual) == without_clean_list(expected):
            continue
        if update:
            open(expected_path, "w").write(actual)
            changed.append(test)
            continue
        if expected is None:
            changed.append((test, [f"no {EXPECTED_NAME}"]))
            continue
        diff = list(difflib.unified_diff(without_clean_list(expected).splitlines(), without_clean_list(actual).splitlines(),
                                         "expected", "actual", lineterm="", n=1))
        changed.append((test, diff[2:]))
    return changed


CHECKRTL_MT = 0  # --mt


def run_test(test, out, timeout):
    test_dir = os.path.join(HERE, test)
    work = os.path.join(out, "work", test)
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    res = {"test": test, "status": "ok", "modules": 0, "wire_bits": 0, "nodes": 0, "unknown_bits": 0,
           "surelog_s": 0.0, "yosys_s": 0.0, "findings": [], "check_undriven": 0, "yosys_loops": 0, "yosys_multi": 0, "detail": ""}

    srcs, top, flags, lang, formal, libs = project(test_dir)
    if not srcs:
        res["status"] = "no_sources"
        return res

    cmd = [SURELOG] + SURELOG_FLAGS + ([lang] if lang else []) + flags + srcs + ["-o", work]
    t0 = time.time()
    try:
        with open(os.path.join(work, "surelog.log"), "w") as log:
            subprocess.run(cmd, cwd=test_dir, stdout=log, stderr=subprocess.STDOUT, timeout=timeout)
    except subprocess.TimeoutExpired:
        res["status"] = "surelog_timeout"
        return res
    finally:
        res["surelog_s"] = time.time() - t0
    uhdm = os.path.join(work, "slpp_all", "surelog.uhdm")
    if not os.path.exists(uhdm):
        res["status"] = "surelog_fail"
        return res

    hier = f"hierarchy -check -top {top}" if top else "hierarchy -check -auto-top"
    # A `# lib:` test instantiates modules its sources never define: read them
    # as undefined-module stubs and resolve them against the library models.
    read = [f"read_uhdm {'-formal ' if formal == '1' else ''}{'-allow-undefined-modules ' if libs else ''}{uhdm}"]
    if libs:
        read.append("read_verilog -lib " + " ".join(libs))
    script = "\n".join(read + [
        hier,
        f"checkrtl{' -mt ' + str(CHECKRTL_MT) if CHECKRTL_MT else ''} -json {os.path.join(work, 'checkrtl.json')}",
        "check",
        # Second opinion on loops: yosys `check` sees them only once the
        # processes are gone and the hierarchy is flat.
        "flatten",
        "proc",
        "check",
    ]) + "\n"
    ys = os.path.join(work, "run.ys")
    open(ys, "w").write(script)
    t0 = time.time()
    log_path = os.path.join(work, "yosys.log")
    try:
        with open(log_path, "w") as log:
            proc = subprocess.run([YOSYS, "-m", UHDM_PLUGIN, "-m", CHECKRTL_PLUGIN, "-s", ys], cwd=test_dir,
                                  stdout=log, stderr=subprocess.STDOUT, timeout=timeout)
    except subprocess.TimeoutExpired:
        res["status"] = "yosys_timeout"
        return res
    finally:
        res["yosys_s"] = time.time() - t0

    log_text = open(log_path, errors="replace").read()
    # The report checkrtl printed, as the test's expected file keeps it.
    with open(os.path.join(work, "checkrtl.report"), "w") as f:
        f.write(normalized_report(log_text))
    json_path = os.path.join(work, "checkrtl.json")
    if not os.path.exists(json_path):
        # Which command stopped the run?
        m = re.search(r"^ERROR: (.*)$", log_text, re.M)
        res["detail"] = m.group(1)[:200] if m else f"exit {proc.returncode}"
        if "Executing CHECKRTL" in log_text:
            res["status"] = "checkrtl_fail"
        elif "Executing HIERARCHY" in log_text:
            res["status"] = "hierarchy_fail"
        else:
            res["status"] = "read_fail"
        return res
    if proc.returncode != 0:
        res["status"] = "check_fail"  # yosys `check` (or exit) failed after checkrtl wrote its file
        m = re.search(r"^ERROR: (.*)$", log_text, re.M)
        res["detail"] = m.group(1)[:200] if m else f"exit {proc.returncode}"

    data = json.load(open(json_path))
    res["rules"] = data.get("rules", [])
    res["modules"] = len(data["modules"])
    res["wire_bits"] = sum(m["wire_bits"] for m in data["modules"])
    res["nodes"] = sum(m["nodes"] for m in data["modules"])
    res["unknown_bits"] = sum(m["unknown_direction_bits"] for m in data["modules"])

    # Split the log: the first `check` is on the netlist checkrtl saw, the
    # second on the flattened, proc'ed one.
    # Loops are counted over both: yosys prints an identical warning once, so
    # a loop the first `check` already saw (one made of cells only) is not
    # repeated by the second.
    res["yosys_loops"] = log_text.count("found logic loop in module")
    cut = log_text.find("Executing FLATTEN pass")
    log_text = log_text[:cut] if cut >= 0 else log_text
    # yosys words a collision with a constant differently.
    res["yosys_multi"] = (log_text.count("multiple conflicting drivers for") +
                          log_text.count("Drivers conflicting with a constant"))
    check_wires = set(_CHECK_UNDRIVEN.findall(log_text))
    res["check_undriven"] = len(check_wires)
    # yosys prints an escaped name for `check`; ours are unescaped.
    check_wires = {(m.lstrip("\\"), w.lstrip("\\")) for m, w in check_wires}

    text = source_text(test_dir, srcs)
    ours = set()
    for f in data["findings"]:
        f["test"] = test
        cross_check(f, text)
        if f["rule"] in ("undriven", "initonly"):
            ours.add((f["module"], f["wire"]))
            f["yosys_check_agrees"] = (f["module"], f["wire"]) in check_wires
        res["findings"].append(f)
    # A grouped array finding names its first element; `check` names them all.
    arrays = {(f["module"], f["array"]) for f in data["findings"] if f.get("array")}
    res["check_only"] = sorted(f"{m}.{w}" for m, w in check_wires - ours
                               if (m, re.sub(r"(\[\d+\])+$", "", w)) not in arrays)
    return res


# --------------------------------------------------------------------------
# Report
# --------------------------------------------------------------------------
def report(out):
    rows = [line.rstrip("\n").split("\t") for line in open(os.path.join(out, "results.tsv"))]
    header, rows = rows[0], [dict(zip(rows[0], r)) for r in rows[1:]]
    findings = [json.loads(line) for line in open(os.path.join(out, "findings.jsonl"))]
    lines = []
    p = lines.append

    status = collections.Counter(r["status"] for r in rows)
    p(f"Tests: {len(rows)}")
    for s, n in status.most_common():
        p(f"  {s:18s} {n}")
    ok = [r for r in rows if r["status"] in ("ok", "check_fail")]
    fixed = {"test", "status", "modules", "wire_bits", "nodes", "unknown_bits", "yosys_loops", "yosys_multi", "suspect",
             "check_undriven", "check_only", "surelog_s", "yosys_s", "detail"}
    rules = [c for c in header if c not in fixed]
    p(f"Checked: {len(ok)} tests, {sum(int(r['modules']) for r in ok)} modules, "
      f"{sum(int(r['wire_bits']) for r in ok)} wire bits, {sum(int(r['nodes']) for r in ok)} graph nodes")
    p(f"Cell port bits with no known direction: {sum(int(r['unknown_bits']) for r in ok)}")
    clean = sum(1 for r in ok if sum(int(r[rule]) for rule in rules) == 0)
    p(f"Tests with no finding: {clean}")
    p("")

    for rule in ("undriven", "initonly", "unused"):
        fs = [f for f in findings if f["rule"] == rule]
        bits = sum(f["bits"] for f in fs)
        p(f"{rule}: {len(fs)} findings, {bits} bits, in {len({f['test'] for f in fs})} tests")
        for label, key in (("verdict", lambda f: f["verdict"]),
                           ("kind", lambda f: f["kind"]),
                           ("wire", lambda f: ("public " if f["public"] else "private ") + (f["port"] + " port" if f["port"] else "wire")),
                           ("extent", lambda f: "whole wire" if f["whole_wire"] else "slice")):
            counts = collections.Counter(key(f) for f in fs)
            p(f"  by {label:8s} " + ", ".join(f"{k}: {n}" for k, n in counts.most_common()))
        if rule == "undriven":
            agree = sum(1 for f in fs if f.get("yosys_check_agrees"))
            p(f"  yosys `check` reports the same wire for {agree} of {len(fs)}")
        p("")

    ours = {r["test"] for r in ok if int(r["combloop"]) > 0}
    theirs = {r["test"] for r in ok if int(r["yosys_loops"]) > 0}
    p(f"combloop: {sum(int(r['combloop']) for r in ok)} findings in {len(ours)} tests; "
      f"yosys `check` (before and after `flatten; proc`) finds loops in {len(theirs)} tests")
    p(f"  both: {len(ours & theirs)}, checkrtl only: {len(ours - theirs)}, yosys only: {len(theirs - ours)}")
    for name, tests in (("checkrtl only", ours - theirs), ("yosys only", theirs - ours)):
        if tests:
            p(f"  {name}: " + " ".join(sorted(tests)[:30]))
    p("")

    ours = {r["test"] for r in ok if int(r["multidriven"]) > 0}
    theirs = {r["test"] for r in ok if int(r["yosys_multi"]) > 0}
    p(f"multidriven: {sum(int(r['multidriven']) for r in ok)} findings in {len(ours)} tests; "
      f"yosys `check` reports multiple drivers in {len(theirs)} tests")
    p(f"  both: {len(ours & theirs)}, checkrtl only: {len(ours - theirs)}, yosys only: {len(theirs - ours)}")
    for name, tests in (("checkrtl only", ours - theirs), ("yosys only", theirs - ours)):
        if tests:
            p(f"  {name}: " + " ".join(sorted(tests)[:40]))
    p("")

    for rule in rules:
        if rule in ("undriven", "initonly", "unused", "combloop", "multidriven"):
            continue  # reported above, with their own cross-checks
        fs = [f for f in findings if f["rule"] == rule]
        p(f"{rule}: {len(fs)} findings in {len({f['test'] for f in fs})} tests (no yosys check to compare with)")
        p("  by kind  " + ", ".join(f"{k}: {n}" for k, n in collections.Counter(f["kind"] for f in fs).most_common()))
        p("")

    only = sum(int(r["check_only"]) for r in ok)
    p(f"Wires yosys `check` calls undriven that checkrtl does not: {only}")
    p("")
    for rule in ("undriven", "initonly", "unused"):
        sus = [f for f in findings if f["rule"] == rule and f["verdict"] == "suspect"]
        p(f"Suspect {rule} findings ({len(sus)}), first 40:")
        for f in sus[:40]:
            p(f"  {f['test']}: {f['module'][:40]}.{f['array'] or f['range']}  refs={f['src_refs']} assigned={f['src_assigned']}  {f['text'][:110]}")
        p("")
    text = "\n".join(lines)
    open(os.path.join(out, "summary.txt"), "w").write(text + "\n")
    print(text)


# Statuses that mean the tooling broke, as opposed to "this test is rejected
# on purpose" (read_fail, hierarchy_fail) or "yosys `check` stopped".
BROKEN = ("checkrtl_fail", "harness_error", "yosys_timeout", "surelog_timeout")


def read_expected():
    """(rule, test) -> 'checkrtl-only' | 'yosys-only', from checkrtl_sweep_expected.txt."""
    expected = {}
    path = os.path.join(HERE, "checkrtl_sweep_expected.txt")
    if os.path.exists(path):
        for line in open(path):
            fields = line.split("#")[0].split()
            if len(fields) >= 3:
                expected[(fields[0], fields[1])] = fields[2]
    return expected


def strict_check(out):
    rows = [line.rstrip("\n").split("\t") for line in open(os.path.join(out, "results.tsv"))]
    rows = [dict(zip(rows[0], r)) for r in rows[1:]]
    problems = []
    for r in rows:
        if r["status"] in BROKEN:
            problems.append(f"{r['test']}: {r['status']} {r['detail']}")
    expected = read_expected()
    seen = {}
    for r in rows:
        if r["status"] not in ("ok", "check_fail"):
            continue
        for rule, theirs_col in (("combloop", "yosys_loops"), ("multidriven", "yosys_multi")):
            ours, theirs = int(r[rule]) > 0, int(r[theirs_col]) > 0
            if ours != theirs:
                seen[(rule, r["test"])] = "checkrtl-only" if ours else "yosys-only"
    for (rule, test), kind in sorted(seen.items()):
        if expected.get((rule, test)) != kind:
            problems.append(f"{test}: {rule} reported by {kind.split('-')[0]} only (not in checkrtl_sweep_expected.txt)")
    tests = {r["test"] for r in rows}
    for (rule, test), kind in sorted(expected.items()):
        if (rule, test) not in seen and test in tests:
            problems.append(f"{test}: {rule} listed as {kind} in checkrtl_sweep_expected.txt, but the two now agree: remove the line")
    # The regression checks itself: every report is the expected one.
    deviations = compare_reports(out, sorted(tests), False)
    with open(os.path.join(out, "deviations.txt"), "w") as f:
        for test, diff in deviations:
            f.write(f"=== {test}\n" + "\n".join(diff) + "\n")
    for test, diff in deviations:
        problems.append(f"{test}: the report is not the one in test/{test}/{EXPECTED_NAME} "
                        f"({sum(1 for d in diff if d[:1] == '+')} lines added, {sum(1 for d in diff if d[:1] == '-')} removed)")
    if deviations:
        print(f"\n{len(deviations)} test(s) deviate from their expected report; the differences are in "
              f"{os.path.join(out, 'deviations.txt')}.\nThe first ones:")
        for test, diff in deviations[:5]:
            print(f"=== {test}")
            for line in diff[:12]:
                print("  " + line)
        print("Inspect them.  If the new reports are right, record them with --update-expected;\n"
              "otherwise fix the code.")
    print()
    if problems:
        print(f"STRICT: {len(problems)} problem(s)")
        for line in problems:
            print("  " + line)
        return 1
    print("STRICT: ok")
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "checkrtl_sweep"))
    ap.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 4) // 2))
    ap.add_argument("--mt", type=int, default=0,
                    help="run checkrtl with -mt <n>; the reports must be the same as without")
    ap.add_argument("--timeout", type=int, default=600, help="seconds, for surelog and for yosys separately")
    ap.add_argument("--tests", nargs="*", help="run only these test directories")
    ap.add_argument("--no-sv-tests", action="store_true", help="skip test/sv_tests/")
    ap.add_argument("--report-only", action="store_true", help="print the report of an earlier run")
    ap.add_argument("--strict", action="store_true",
                    help="exit 1 when checkrtl crashes or times out on a test, when its report is not "
                         "the one in the test's checkrtl.expected, or when its loops or multiple "
                         "drivers and yosys's differ on a test not listed in checkrtl_sweep_expected.txt")
    ap.add_argument("--update-expected", action="store_true",
                    help="rewrite test/<test>/checkrtl.expected with the report of this run (or, with "
                         "--report-only, of the earlier run), for the tests where it differs")
    args = ap.parse_args()
    out = os.path.abspath(args.out)

    def finish():
        if args.update_expected:
            ran = [line.split("\t")[0] for line in open(os.path.join(out, "results.tsv"))][1:]
            changed = compare_reports(out, ran, True)
            print(f"updated {EXPECTED_NAME} of {len(changed)} test(s)" + (": " + " ".join(changed[:20]) if changed else ""))
        return strict_check(out) if args.strict else 0

    if args.report_only:
        report(out)
        return finish()

    for tool in (SURELOG, YOSYS, UHDM_PLUGIN, CHECKRTL_PLUGIN):
        if not os.path.exists(tool):
            sys.exit(f"missing {tool}: build the project first")

    tests = args.tests if args.tests else discover(not args.no_sv_tests)
    os.makedirs(out, exist_ok=True)
    global CHECKRTL_MT
    CHECKRTL_MT = args.mt
    print(f"checkrtl sweep: {len(tests)} tests, {args.jobs} jobs, output in {out}", flush=True)

    results = []
    t0 = time.time()
    with cf.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        futures = {pool.submit(run_test, t, out, args.timeout): t for t in tests}
        for n, fut in enumerate(cf.as_completed(futures), 1):
            try:
                results.append(fut.result())
            except Exception as exc:  # a broken test must not stop the sweep
                results.append({"test": futures[fut], "status": "harness_error", "detail": repr(exc)[:200],
                                "modules": 0, "wire_bits": 0, "nodes": 0, "unknown_bits": 0, "surelog_s": 0.0,
                                "yosys_s": 0.0, "findings": [], "check_undriven": 0, "yosys_loops": 0, "yosys_multi": 0})
            if n % 100 == 0 or n == len(tests):
                print(f"  {n}/{len(tests)} done, {time.time() - t0:.0f}s", flush=True)

    results.sort(key=lambda r: r["test"])
    rules = sorted({rule for r in results for rule in r.get("rules", [])})
    cols = (["test", "status", "modules", "wire_bits", "nodes", "unknown_bits"] + rules +
            ["yosys_loops", "yosys_multi", "suspect", "check_undriven", "check_only", "surelog_s", "yosys_s", "detail"])
    with open(os.path.join(out, "results.tsv"), "w") as tsv, open(os.path.join(out, "findings.jsonl"), "w") as jl:
        tsv.write("\t".join(cols) + "\n")
        for r in results:
            fs = r["findings"]
            row = dict(r)
            for rule in rules:
                row[rule] = sum(1 for f in fs if f["rule"] == rule)
            row["suspect"] = sum(1 for f in fs if f["verdict"] == "suspect")
            row["check_only"] = len(r.get("check_only", []))
            row["surelog_s"] = f"{r['surelog_s']:.1f}"
            row["yosys_s"] = f"{r['yosys_s']:.1f}"
            row["detail"] = (r.get("detail") or " ".join(r.get("check_only", [])[:5])).replace("\t", " ")
            tsv.write("\t".join(str(row[c]) for c in cols) + "\n")
            for f in fs:
                jl.write(json.dumps(f) + "\n")
    print(f"sweep finished in {time.time() - t0:.0f}s\n", flush=True)
    report(out)
    return finish()


if __name__ == "__main__":
    sys.exit(main())
