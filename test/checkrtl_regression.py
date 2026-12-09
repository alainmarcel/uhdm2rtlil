#!/usr/bin/env python3
"""Run the checkrtl plugin on the top module of every core the repository
sweeps, and report what it finds and what it costs.

The cores are listed in test/checkrtl_regression/cores.json: the in-repository
ones (Ibex, rp32, CVA6, the two cores of test/checkrtl_cores), the chips
fetched at a pinned commit (Caliptra, Pavona) and one top per external family
of test/ext_ip (VeeR, BlackParrot, XiangShan, OpenPiton, ...).

For each core:

  1. fetch     the sources, when they are not in the repository (and generate
               the RTL of the Chisel / SpinalHDL / Bender families)
  2. elaborate Surelog -> UHDM
  3. check     yosys: read_uhdm; hierarchy -check -top <top>; checkrtl -rule all
               ("blackboxes": true in cores.json: the cells the design does
               not define stay black boxes)

and for each one the run records: the status, the number of violations (in
total, waived, and per rule), the size of the design, the wall-clock time and
the peak memory of the elaboration and of the check.

Output:
  stdout                     one line per core, every difference from the
                             record as readable text, a table, the failures
                             (--show: also the violations of each core)
  <out>/results.json         the table, complete (per-rule counts, details)
  <out>/results.md           the table in Markdown (also --md FILE)
  <out>/<core>/              the logs, the report, checkrtl's JSON, diff.txt

The run checks itself against the record, test/checkrtl_regression/:

  expected/<core>.json   the violations of the core: for each one the rule,
                         the kind, the module, the signal and the source
                         location (and the status of a core that fails)
  results.json, .md      the table of the recording run, with its times and
                         peak memory (they order the nightly rotation; a run
                         is not compared with them)

Any difference is an error (exit code 1), and each one is printed: the
violation that appeared ("+") or went away ("-"), a count or a status that
changed, a core that has no record.  --update records this run instead (the
cores it did not run keep their record) and prints the size of what it wrote.

--max-violations N keeps the first N violations of each rule (in the order of
module, signal, location) in the report, in the record and in the comparison;
the counts are always complete.  Without it every violation is kept.  The
record is made with --max-violations 1000, which is also what the nightly
workflow runs with: a record that has them all is six times larger.

Which cores:
  checkrtl_regression.py                    all of them
  checkrtl_regression.py veer-el2 cva6      these
  checkrtl_regression.py --max-mb 10000     those that fit in that much memory,
                                            going by the recorded peaks
  checkrtl_regression.py --night auto       tonight's share of the cores that
                                            fit on a hosted runner: the cores
                                            are split over --nights (7) nights
                                            of about equal run time, so a week
                                            covers them all (--plan prints it)
  checkrtl_regression.py --list             the names

Run a full sweep under a memory guard: the largest cores need 20 to 40 GB.
"""
import argparse
import datetime
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import threading
import concurrent.futures as cf

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
from checkrtl_sweep import project  # noqa: E402

DATA = os.path.join(HERE, "checkrtl_regression")
CORES_JSON = os.path.join(DATA, "cores.json")
RECORDED_JSON = os.path.join(DATA, "results.json")
RECORDED_MD = os.path.join(DATA, "results.md")
EXPECTED = os.path.join(DATA, "expected")
# --update warns about a recorded file that is larger (bytes).
EXPECTED_FILE_LIMIT = 2 << 20
SURELOG = os.path.join(ROOT, "build", "third_party", "Surelog", "bin", "surelog")
YOSYS = os.path.join(ROOT, "out", "current", "bin", "yosys")
UHDM_PLUGIN = os.path.join(ROOT, "build", "uhdm2rtlil.so")
CHECKRTL_PLUGIN = os.path.join(ROOT, "build", "checkrtl.so")

# What the nightly workflow runs on a hosted runner (16 GB): the cores whose
# recorded peak is under CI_MAX_MB, spread over CI_NIGHTS nights.  The peak
# is a resident size and the workflow limits the address space (to 15 GB),
# which is a third larger for Surelog on the big designs: hence the margin.
CI_MAX_MB = 10000
CI_NIGHTS = 7
# The run time assumed for a core that has no recorded one, when planning.
UNKNOWN_SECONDS = 600

FETCH_LOCK = threading.Lock()
# The process groups of the tools that are running, to end them with the run.
RUNNING = set()


def stop_tools(signum=None, frame=None):
    for pid in list(RUNNING):
        try:
            os.killpg(pid, signal.SIGKILL)
        except OSError:
            pass
    if signum is not None:
        sys.exit(f"stopped by signal {signum}")


class Failed(Exception):
    """A step of a core failed: (status, detail)."""

    def __init__(self, status, detail=""):
        super().__init__(status)
        self.status, self.detail = status, detail


# --------------------------------------------------------------------------
# Running a tool
# --------------------------------------------------------------------------
def timed(cmd, log, timeout, cwd, env=None, mem_limit_mb=0):
    """Run cmd with its output in `log`.  Returns (exit code, seconds, peak
    resident memory in MB of the largest process); exit code None on a
    timeout, after which the whole process group is killed."""
    stats = log + ".time"
    if os.path.exists(stats):
        os.remove(stats)
    if mem_limit_mb:
        cmd = ["bash", "-c", f"ulimit -Sv {int(mem_limit_mb) * 1024}; exec \"$@\"", "--"] + list(cmd)
    with open(log, "w") as out:
        proc = subprocess.Popen(["/usr/bin/time", "-f", "%e %M", "-o", stats] + list(cmd), stdout=out,
                                stderr=subprocess.STDOUT, cwd=cwd, env=env, start_new_session=True)
        RUNNING.add(proc.pid)
        try:
            code = proc.wait(timeout=timeout)
        except subprocess.TimeoutExpired:
            try:
                os.killpg(proc.pid, signal.SIGKILL)
            except OSError:
                pass
            proc.wait()
            return None, float(timeout), 0.0
        finally:
            RUNNING.discard(proc.pid)
    try:
        with open(stats) as f:
            seconds, kb = f.read().split()[-2:]
        return code, float(seconds), int(kb) / 1024.0
    except (OSError, ValueError):
        return code, 0.0, 0.0


def tail(path, pattern=None, limit=200):
    """The first line of a log that matches, else its last line."""
    try:
        with open(path, errors="replace") as f:
            lines = [l.strip() for l in f if l.strip() and len(l) < 2000]
    except OSError:
        return ""
    if pattern:
        for l in lines:
            if re.search(pattern, l):
                return l[:limit]
    return lines[-1][:limit] if lines else ""


def out_of_memory(path):
    try:
        with open(path, errors="replace") as f:
            text = f.read()[-200000:]
    except OSError:
        return False
    return bool(re.search(r"bad_alloc|Cannot allocate memory|out of memory|Out of memory", text))


def fetch(what, arg, work, timeout):
    """Fetch (and generate) sources through core_sweep's helpers, in a
    process of its own: they print, and they exit when a generator fails.
    Returns the directory they answer."""
    code = ("import sys; sys.path.insert(0, sys.argv[1]); import core_sweep; "
            "f = getattr(core_sweep, sys.argv[2]); r = f(*sys.argv[3:]); print('FETCHED ' + str(r))")
    log = os.path.join(work, "fetch.log")
    with FETCH_LOCK:   # two cores of one family must not clone at once
        rc, seconds, _ = timed([sys.executable, "-c", code, HERE, what] + ([arg] if arg else []), log, timeout, HERE)
    where = tail(log, r"^FETCHED ")
    if rc != 0 or not where.startswith("FETCHED "):
        raise Failed("fetch failed" if rc is not None else "fetch timeout", tail(log, r"FAILED|MISSING|rror"))
    return where[len("FETCHED "):], seconds


# --------------------------------------------------------------------------
# Elaboration, per kind of core.  Each returns a dict:
#   uhdm, top (None: -auto-top), cwd (of yosys), options (of checkrtl),
#   elab_s, elab_mb (None when the UHDM of an earlier run was reused)
# --------------------------------------------------------------------------
def surelog(args_, work, opts, fresh):
    uhdm = os.path.join(work, "slpp_all", "surelog.uhdm")
    if not fresh and os.path.isfile(uhdm) and os.path.getsize(uhdm) > 0 and \
            os.path.getmtime(uhdm) >= os.path.getmtime(SURELOG):
        return uhdm, None, None
    shutil.rmtree(os.path.join(work, "slpp_all"), ignore_errors=True)
    log = os.path.join(work, "surelog.log")
    rc, seconds, mb = timed([SURELOG] + args_ + ["-o", work], log, opts.timeout, opts.cwd_for_surelog,
                            mem_limit_mb=opts.mem_limit_mb)
    # Surelog exits with an error code when the design has an error of its
    # own and still writes the database: the database is what counts.
    if not os.path.isfile(uhdm) or os.path.getsize(uhdm) == 0:
        if rc is None:
            raise Failed("elaboration timeout", f"Surelog, {opts.timeout} s")
        if out_of_memory(log):
            raise Failed("out of memory", "Surelog")
        raise Failed("elaboration failed", tail(log, r"\[(FATAL|ERROR)\]|what\(\)"))
    return uhdm, seconds, mb


def listed(path, var, value):
    with open(path) as f:
        return [l.strip().replace("${%s}" % var, value) for l in f if l.strip()]


def elab_test(core, work, opts):
    test_dir = os.path.join(HERE, core["test"])
    srcs, top, flags, lang, _, _ = project(test_dir)
    if not srcs:
        raise Failed("elaboration failed", f"no sources in test/{core['test']}")
    opts.cwd_for_surelog = test_dir
    uhdm, s, mb = surelog(["-parse", "-nobuiltin", "-nocache", "-DSYNTHESIS", "-filterprotected"] +
                          ([lang] if lang else []) + flags + srcs, work, opts, opts.fresh)
    return {"uhdm": uhdm, "top": top or None, "cwd": test_dir, "elab_s": s, "elab_mb": mb}


def elab_cva6(core, work, opts):
    src = os.path.join(HERE, "cva6_equiv")
    with open(os.path.join(src, "cva6.flist")) as f:
        text = f.read().replace("__CVA6_RTL__", os.path.join(src, "rtl"))
    text = text.replace("cv64a6_imafdc_sv39_config_pkg.sv", core["config"] + "_config_pkg.sv")
    filelist = os.path.join(work, "cva6.f")
    with open(filelist, "w") as f:
        f.write(text)
    opts.cwd_for_surelog = work
    uhdm, s, mb = surelog(["-parse", "-sverilog", "-mt", "4", "-f", filelist, "-top", "cva6"], work, opts, opts.fresh)
    return {"uhdm": uhdm, "top": "cva6", "cwd": work, "elab_s": s, "elab_mb": mb}


def elab_chip(core, work, opts):
    chip = core["chip"]
    if chip == "caliptra":
        src, var, how = os.path.join(HERE, "caliptra_chip"), "CALIPTRA", "_fetch_caliptra"
    else:
        src, var, how = os.path.join(HERE, "pavona_chips", chip), "PAVONA", "_fetch_pavona"
    where, fetch_s = fetch(how, None, work, opts.fetch_timeout)
    incs = ["-I" + d for d in listed(os.path.join(src, "incs.txt"), var, where)]
    srcs = listed(os.path.join(src, "srcs.txt"), var, where)
    opts.cwd_for_surelog = work
    uhdm, s, mb = surelog(["-parse", "-sverilog", "-mt", "4", "-DSYNTHESIS"] + incs + ["-top", core["top"]] + srcs,
                          work, opts, opts.fresh)
    return {"uhdm": uhdm, "top": core["top"], "cwd": work, "elab_s": s, "elab_mb": mb, "fetch_s": fetch_s}


def elab_core(core, work, opts):
    """A core of test/checkrtl_cores, the way test/checkrtl_cores.py reads it."""
    src = os.path.join(HERE, "checkrtl_cores", core["core"])
    with open(os.path.join(src, "config.json")) as f:
        config = json.load(f)
    filelist = os.path.join(work, "files.f")
    with open(os.path.join(src, config["filelist"])) as f:
        text = f.read().replace("@ROOT@", ROOT)
    with open(filelist, "w") as f:
        f.write(text)
    opts.cwd_for_surelog = work
    uhdm, s, mb = surelog(["-parse", "-nobuiltin", "-nocache", "-DSYNTHESIS", "-sv"] + config.get("surelog_flags", []) +
                          ["-top", config["top"], "-f", filelist], work, opts, opts.fresh)
    options = []
    for key, option in (("sdc", "-sdc"), ("waivers", "-waivers")):
        if key in config:
            options += [option, os.path.join(src, config[key])]
    return {"uhdm": uhdm, "top": config["top"], "cwd": src, "options": options, "elab_s": s, "elab_mb": mb}


def elab_ext(core, work, opts):
    """One module of an external family: test/ext_ip/ext_flow.py builds its
    source closure and its wrappers, and runs Surelog (--uhdm-only)."""
    family, module = core["family"], core["module"]
    where, fetch_s = fetch("_fetch_ext", family, work, opts.fetch_timeout)
    ext_work = os.path.join(HERE, "ext_ip", "work", family, module + "__uhdm")
    if opts.fresh:
        shutil.rmtree(os.path.join(ext_work, "slpp_all"), ignore_errors=True)
    rows = os.path.join(work, "ext_rows.json")
    if os.path.exists(rows):
        os.remove(rows)
    env = dict(os.environ, EXT_IP_ROOT=where)
    if opts.mem_limit_mb:
        env["MEM_LIMIT_KB"] = str(int(opts.mem_limit_mb) * 1024)
    log = os.path.join(work, "surelog.log")
    rc, seconds, mb = timed([sys.executable, os.path.join(HERE, "ext_ip", "ext_flow.py"), family, module,
                             "--uhdm-only", "--jobs", "1", "--out", rows], log, opts.timeout, HERE, env=env)
    if rc is None:
        raise Failed("elaboration timeout", f"Surelog, {opts.timeout} s")
    try:
        with open(rows) as f:
            row = json.load(f)[0]
    except (OSError, ValueError, IndexError):
        raise Failed("elaboration failed", tail(log, r"rror|Traceback") or f"ext_flow.py exit {rc}")
    if "uhdm" not in row:
        flow_log = os.path.join(ext_work, "surelog.log")
        if out_of_memory(flow_log):
            raise Failed("out of memory", "Surelog")
        raise Failed("elaboration failed", (row.get("note") or tail(flow_log, r"\[(SNT|ERR|FTL):\w+\]") or
                                            row.get("formal") or "")[:200])
    cached = row.get("uhdm_cached")
    return {"uhdm": row["uhdm"], "top": row["top"], "cwd": ext_work, "fetch_s": fetch_s,
            "elab_s": None if cached else seconds, "elab_mb": None if cached else mb}


ELABORATE = {"test": elab_test, "cva6": elab_cva6, "chip": elab_chip, "core": elab_core, "ext": elab_ext}


# --------------------------------------------------------------------------
# One core
# --------------------------------------------------------------------------
def run_core(core, opts, recorded):
    name = core["name"]
    work = os.path.join(opts.out, name)
    os.makedirs(work, exist_ok=True)
    row = {"name": name, "title": core["title"], "status": "ok", "detail": ""}
    opts = argparse.Namespace(**vars(opts))   # cwd_for_surelog is per core
    if opts.reports:
        # No tool is run: the recorded row, and checkrtl's JSON of the run that made it.
        result = os.path.join(work, "checkrtl.json")
        if name not in recorded or (recorded[name]["status"] == "ok" and not os.path.isfile(result)):
            sys.exit(f"--reports: {name} has no recorded row or no {result}")
        row = {k: v for k, v in recorded[name].items() if k not in ("date", "commit")}
        if row["status"] == "ok":
            with open(result) as f:
                data = json.load(f)
            row["violations"], row["waived"] = data["summary"]["violations"], data["summary"]["waived"]
            opts.found[name], opts.texts[name] = snapshot(row, data, opts.max_violations)
        finish(row, work, opts)
        return row
    try:
        elab = ELABORATE[core["kind"]](core, work, opts)
        elab["blackboxes"] = core.get("blackboxes", False)
        row["top"] = elab["top"] or "(auto)"
        if elab.get("fetch_s", 0) >= 1:
            row["fetch_s"] = round(elab["fetch_s"], 1)
        if elab["elab_s"] is None:
            # The UHDM of an earlier run: keep the cost recorded for it.
            row["elab_reused"] = True
            for key in ("elab_s", "elab_mb"):
                if key in recorded.get(name, {}):
                    row[key] = recorded[name][key]
        else:
            row["elab_s"], row["elab_mb"] = round(elab["elab_s"], 1), round(elab["elab_mb"])
        check(row, elab, work, opts)
    except Failed as e:
        row["status"], row["detail"] = e.status, e.detail
    row["peak_mb"] = max(row.get("elab_mb", 0), row.get("check_mb", 0))
    finish(row, work, opts)
    return row


def finish(row, work, opts):
    """Compare the core with its record, and print its lines."""
    name = row["name"]
    if row["status"] != "ok":
        opts.found[name] = {"core": name, "status": row["status"]}
    found = opts.found[name]
    texts = opts.texts.pop(name, {})
    diff = differences(found, load_expected(name), texts)
    opts.diffs[name] = diff
    with open(os.path.join(work, "diff.txt"), "w") as f:
        f.write("".join(line + "\n" for line in diff or []))
    with opts.print_lock:
        print(progress_line(row), flush=True)
        if opts.show and row["status"] == "ok":
            print("\n".join(show_lines(found, texts)), flush=True)
        if not opts.update:
            print_diff(name, diff)


def check(row, elab, work, opts):
    report = os.path.join(work, "checkrtl.report")
    result = os.path.join(work, "checkrtl.json")
    for path in (report, result):
        if os.path.exists(path):
            os.remove(path)
    command = " ".join(["checkrtl", opts.rules, "-mt", str(opts.mt), "-max-violations", str(opts.max_violations)] +
                       elab.get("options", []) + ["-json", result])
    # "blackboxes": the design instantiates cells it does not define (a
    # technology clock gate, a macro), and they stay black boxes.
    read, strict = ("read_uhdm -allow-undefined-modules", "") if elab.get("blackboxes") else ("read_uhdm", " -check")
    hierarchy = f"hierarchy{strict} -top {elab['top']}" if elab["top"] else f"hierarchy{strict} -auto-top"
    script = os.path.join(work, "run.ys")
    with open(script, "w") as f:
        f.write(f"plugin -i {UHDM_PLUGIN}\nplugin -i {CHECKRTL_PLUGIN}\n{read} {elab['uhdm']}\n"
                f"{hierarchy}\ntee -q -o {report} {command}\n")
    log = os.path.join(work, "yosys.log")
    rc, seconds, mb = timed([YOSYS, "-q", "-l", log, "-s", script], os.path.join(work, "yosys.out"), opts.timeout,
                            elab["cwd"], mem_limit_mb=opts.mem_limit_mb)
    row["check_s"], row["check_mb"] = round(seconds, 1), round(mb)
    if rc is None:
        raise Failed("check timeout", f"yosys, {opts.timeout} s")
    if rc != 0 or not os.path.isfile(result):
        if out_of_memory(log) or out_of_memory(os.path.join(work, "yosys.out")) or rc in (137, -9):
            raise Failed("out of memory", "yosys")
        raise Failed("check failed", tail(log, r"^ERROR") or tail(os.path.join(work, "yosys.out")) or f"yosys exit {rc}")
    with open(result) as f:
        data = json.load(f)
    summary = data["summary"]
    row["violations"], row["waived"] = summary["violations"], summary["waived"]
    row["rules"] = {r["rule"]: r["violations"] for r in summary["rules"] if r["violations"]}
    opts.found[row["name"]], opts.texts[row["name"]] = snapshot(row, data, opts.max_violations)
    row["modules"] = len(data.get("modules", []))
    row["ff_bits"] = data.get("flip_flop_bits", 0)
    row["clock_domains"] = len(data.get("clocks", []))
    with open(report, errors="replace") as f:
        text = f.read()
    m = re.search(r"^\s*(\d+) instances?,", text, re.M)
    if m:
        row["instances"] = int(m.group(1))
    m = re.search(r"checkrtl resources: ([\d.]+) s", text)
    if m:
        row["checkrtl_s"] = round(float(m.group(1)), 1)


# --------------------------------------------------------------------------
# The violations of a core, and their comparison with the record
# --------------------------------------------------------------------------
def short_module(name):
    r"""`$paramod\ibex_csr\Width=...` and `$paramod$<hash>\ibex_csr`: ibex_csr."""
    m = re.match(r"\\?\$paramod(?:\$[0-9a-f]+)?\\([^\\]+)", name)
    return m.group(1) if m else name.lstrip("\\")


def stable(text):
    """Without the serial number of a generated name (`$auto$...$1234`) and
    the line of the reader's source in it (`$auto$expression.cpp:20963:`),
    which move with any change of the reader."""
    return re.sub(r"(\$auto\$[\w.]+):\d+:", r"\1:", re.sub(r"\$\d+", "$", text))


def finding_key(f):
    """The core of a violation: (module, signal, location, kind, waived)."""
    return (short_module(f["module"]), stable(f.get("range") or f.get("wire") or f.get("object", "")),
            re.sub(r"[^\s|]*/", "", f.get("src", "")),
            f["kind"], bool(f["waived"]))


# The measure a violation carries, read from its text: recorded and compared
# with it, so that a score that moves is a difference.  (rule, kind): the
# text, and how the measure is written in the record.
VALUES = {
    ("testability", "controllability"): (
        r"controllability (\S+): .*\(SCOAP: (\S+) signals? to set for a 0, (\S+) for a 1\)",
        "{0}, SCOAP {1} for a 0 and {2} for a 1"),
    ("testability", "observability"): (
        r"observability (\S+): .*\(SCOAP: (\S+) signals? to set for one to show\)", "{0}, SCOAP {1}"),
    ("dftscore", "module"): (
        r"rank (\d+) of (\d+), DFT score (\d+)/100: (.*); average controllability (\S+), "
        r"average observability (\S+);",
        "score {2}, rank {0} of {1}, {3}, controllability {4}, observability {5}"),
    ("dftscore", "design"): (
        r"DFT score of the design: (\d+)/100\. Scan (\S+) \((\d+) of (\d+) flip-flop bits .*, "
        r"average controllability (\S+), average observability (\S+), over (\d+) modules?;",
        "score {0}, scan {1} ({2} of {3} bits), controllability {4}, observability {5}, modules {6}"),
}


def finding_value(f):
    """`0.0007, SCOAP 20` for an observability, `score 13, rank 1 of 29, ...`
    for a module's DFT score; None for a violation that has no measure."""
    how = VALUES.get((f["rule"], f["kind"]))
    if not how:
        return None
    m = re.search(how[0], f.get("text", ""))
    if not m:
        sys.exit(f"{f['rule']} [{f['kind']}]: no measure is read from its text, VALUES is to be brought up to date:\n"
                 f"  {f.get('text', '')}")
    return how[1].format(*m.groups())


def snapshot(row, data, cap):
    """What is recorded for a core that was checked, and the text of each
    violation that is kept (for the lines of a difference)."""
    per, texts = {}, {}
    score = None
    for f in data["findings"]:
        key = finding_key(f)
        value = finding_value(f)
        per.setdefault(f["rule"], []).append((key, value or ""))
        texts[(f["rule"], key)] = f.get("text", "")
        if (f["rule"], f["kind"]) == ("dftscore", "design"):
            score = int(value.split(",")[0].split()[1])
    for pairs in per.values():
        pairs.sort()
    kept = {rule: pairs[:cap] if cap else pairs for rule, pairs in sorted(per.items())}
    texts = {(rule, key): texts[(rule, key)] for rule, pairs in kept.items() for key, _ in pairs}
    found = {"core": row["name"], "status": "ok", "top": row["top"], "violations": row["violations"],
             "waived": row["waived"], "max_violations": cap}
    if score is not None:
        found["dft_score"] = row["dft_score"] = score
    found["rules"] = {rule: len(pairs) for rule, pairs in sorted(per.items())}
    found["findings"] = {rule: [key for key, _ in pairs] for rule, pairs in kept.items()}
    # Beside each violation of "findings", its measure ("" when it has none).
    found["values"] = {rule: [value for _, value in pairs] for rule, pairs in kept.items()
                       if any(value for _, value in pairs)}
    return found, texts


def expected_path(name):
    return os.path.join(EXPECTED, name + ".json")


def write_expected(found):
    """One violation per line, under its rule and its module:
    [kind, signal, location], then its measure when it has one (a
    controllability, a DFT score), then "waived" when it is."""
    head = {k: v for k, v in found.items() if k not in ("findings", "values")}
    lines = ["{"] + [f" {json.dumps(k)}: {json.dumps(v)}," for k, v in head.items()]
    if "findings" not in found:
        lines[-1] = lines[-1][:-1]
    else:
        lines.append(' "findings": {')
        for rule, keys in found["findings"].items():
            lines.append(f"  {json.dumps(rule)}: {{")
            modules = {}
            values = found.get("values", {}).get(rule) or [""] * len(keys)
            for (module, signal, src, kind, waived), value in zip(keys, values):
                modules.setdefault(module, []).append([kind, signal, src] + ([value] if value else []) +
                                                      (["waived"] if waived else []))
            for module, entries in modules.items():
                lines.append(f"   {json.dumps(module)}: [")
                lines += [f"    {json.dumps(e)}," for e in entries]
                lines[-1] = lines[-1][:-1]
                lines.append("   ],")
            lines[-1] = lines[-1][:-1]
            lines.append("  },")
        if found["findings"]:
            lines[-1] = lines[-1][:-1]
        lines.append(" }")
    lines.append("}")
    os.makedirs(EXPECTED, exist_ok=True)
    path = expected_path(found["core"])
    with open(path, "w") as f:
        f.write("\n".join(lines) + "\n")
    return os.path.getsize(path)


def load_expected(name):
    path = expected_path(name)
    if not os.path.isfile(path):
        return None
    with open(path) as f:
        old = json.load(f)
    if "findings" in old:
        pairs = {rule: sorted(((module, stable(e[1]), e[2], e[0], e[-1] == "waived"),
                               e[3] if len(e) > 3 and e[3] != "waived" else "")
                              for module, entries in modules.items() for e in entries)
                 for rule, modules in old["findings"].items()}
        old["findings"] = {rule: [key for key, _ in p] for rule, p in pairs.items()}
        old["values"] = {rule: [value for _, value in p] for rule, p in pairs.items() if any(v for _, v in p)}
    return old


def readable(rule, key):
    module, signal, src, kind, waived = key
    return f"{rule} [{kind}] {module}" + (f".{signal}" if signal else "") + (f"  {src}" if src else "") + \
        ("  (waived)" if waived else "")


def show_lines(found, texts):
    lines = []
    for rule, keys in found["findings"].items():
        total = found["rules"][rule]
        lines.append(f"     {rule}: {total:,}" + (f", the first {len(keys):,}" if len(keys) < total else ""))
        for key in keys:
            lines.append("       " + readable(rule, key)[len(rule) + 1:])
            if texts.get((rule, key)):
                lines.append("           " + texts[(rule, key)])
    return lines


def differences(new, old, texts):
    """The lines that tell this run from the record: [] when they are the
    same, None when the core has no record."""
    if old is None:
        return None
    if new["status"] != "ok" or old["status"] != "ok":
        return [] if new["status"] == old["status"] else [f"status: {old['status']} -> {new['status']}"]
    lines = [f"{what}: {old[what]} -> {new[what]}" for what in ("top", "violations", "waived") if old[what] != new[what]]
    if "dft_score" in old and old["dft_score"] != new.get("dft_score"):
        lines.append(f"DFT score: {old['dft_score']} -> {new.get('dft_score', 'none')}")
    caps = [c for c in (new["max_violations"], old["max_violations"]) if c]
    cap = min(caps) if caps else None
    for rule in sorted(set(new["rules"]) | set(old["rules"])):
        before, after = old["rules"].get(rule, 0), new["rules"].get(rule, 0)
        if before != after:
            lines.append(f"{rule}: {before} -> {after} violations")
        was, now = old["findings"].get(rule, [])[:cap], new["findings"].get(rule, [])[:cap]
        # The measures, of the violations that both have.  A record made
        # before they were kept has none: nothing to compare.
        if rule in old.get("values", {}):
            before_v, after_v = measures(was, old["values"][rule]), measures(now, new.get("values", {}).get(rule, []))
            for key in sorted(set(before_v) & set(after_v)):
                if before_v[key] != after_v[key] and len(before_v[key]) == len(after_v[key]):
                    lines += [f"~ {readable(rule, key)}\n      {a}  ->  {b}"
                              for a, b in zip(before_v[key], after_v[key]) if a != b]
        if was == now:
            continue
        gone, come = count(was), count(now)
        for key in sorted(set(gone) | set(come)):
            n = come.get(key, 0) - gone.get(key, 0)
            text = texts.get((rule, key), "")
            lines += [f"{'+' if n > 0 else '-'} {readable(rule, key)}" +
                      (f"\n      {text[:300]}" if n > 0 and text else "")] * abs(n)
        if cap and max(before, after) > cap:
            lines.append(f"  ({rule}: the first {cap} of {after} are compared, in the order of module, signal and "
                         f"location: one that appears pushes the last one out)")
    return lines


def measures(keys, values):
    """key: its measures (several when the instances of a module share it)."""
    by = {}
    for key, value in zip(keys, values):
        by.setdefault(key, []).append(value)
    return by


def count(keys):
    n = {}
    for key in keys:
        n[key] = n.get(key, 0) + 1
    return n


def print_diff(name, diff, limit=60):
    rel = os.path.relpath(expected_path(name), ROOT)
    if diff is None:
        print(f"     NO RECORD: {rel} does not exist (--update records the core)", flush=True)
    elif diff:
        shown = [line for d in diff for line in d.split("\n")]
        print(f"     DIFFERENT from {rel}:", flush=True)
        print("\n".join("       " + line for line in shown[:limit]), flush=True)
        if len(shown) > limit:
            print(f"       ... {len(shown) - limit} more lines in <out>/{name}/diff.txt", flush=True)


def verdict(row, diff, old):
    """(text, is an error)"""
    if diff is None:
        return "NO RECORD", True
    if diff:
        if row["status"] != "ok":
            return "REGRESSION", True
        if old["status"] != "ok":
            return f"DIFFERENT: checked (was: {old['status']})", True
        moved = sum(1 for d in diff if d[:1] == "~")
        return (f"DIFFERENT: {sum(1 for d in diff if d[:1] in '+-')} violations" +
                (f", {moved} measures" if moved else "")), True
    return ("same" if row["status"] == "ok" else "known failure"), False


# --------------------------------------------------------------------------
# Reports
# --------------------------------------------------------------------------
def num(row, key, unit=""):
    if key not in row or row[key] is None:
        return "-"
    return f"{row[key]:,.0f}{unit}"


def progress_line(row):
    if row["status"] != "ok":
        return f"FAIL {row['name']}: {row['status']}" + (f" ({row['detail']})" if row["detail"] else "")
    return (f"ok   {row['name']}: {row['violations']} violations, elaboration {num(row, 'elab_s', ' s')} "
            f"{num(row, 'elab_mb', ' MB')}, check {num(row, 'check_s', ' s')} {num(row, 'check_mb', ' MB')}")


COLUMNS = [("core", "<"), ("top", "<"), ("status", "<"), ("flip-flop bits", ">"), ("DFT score", ">"),
           ("violations", ">"), ("waived", ">"),
           ("elab s", ">"), ("elab MB", ">"), ("check s", ">"), ("check MB", ">")]


def cells(row):
    return [row["name"], row.get("top", "-"), row["status"], num(row, "ff_bits"), num(row, "dft_score"),
            num(row, "violations"),
            num(row, "waived"), num(row, "elab_s") + ("*" if row.get("elab_reused") else ""), num(row, "elab_mb"),
            num(row, "check_s"), num(row, "check_mb")]


def totals(rows):
    ok = [r for r in rows if r["status"] == "ok"]
    return [f"{len(ok)} of {len(rows)} checked", "", "", f"{sum(r.get('ff_bits', 0) for r in ok):,}", "",
            f"{sum(r['violations'] for r in ok):,}", f"{sum(r['waived'] for r in ok):,}",
            f"{sum(r.get('elab_s') or 0 for r in rows):,.0f}", f"{max([r.get('elab_mb') or 0 for r in rows] + [0]):,.0f}",
            f"{sum(r.get('check_s') or 0 for r in rows):,.0f}", f"{max([r.get('check_mb') or 0 for r in rows] + [0]):,.0f}"]


def text_table(rows, verdicts=None):
    head = [c for c, _ in COLUMNS] + (["against the record"] if verdicts else [])
    align = [a for _, a in COLUMNS] + ["<"]
    body = [cells(r) + ([verdicts[r["name"]][0]] if verdicts else []) for r in rows]
    body.append(totals(rows) + ([""] if verdicts else []))
    width = [max(len(line[i]) for line in [head] + body) for i in range(len(head))]

    def fmt(line):
        return "  ".join(f"{c:{align[i]}{width[i]}}" for i, c in enumerate(line)).rstrip()
    rule = "  ".join("-" * w for w in width)
    lines = [fmt(head), rule] + [fmt(l) for l in body[:-1]] + [rule, fmt(body[-1])]
    if any(r.get("elab_reused") for r in rows):
        lines.append("* the UHDM of an earlier run was reused: the recorded elaboration cost (--fresh elaborates again)")
    return "\n".join(lines)


def failures(rows):
    return [f"  {r['name']}: {r['status']}" + (f": {r['detail']}" if r["detail"] else "")
            for r in rows if r["status"] != "ok"]


def markdown(rows, verdicts=None, title=None, info=None, diffs=None, limit=40):
    lines = [f"## {title}", ""] if title else []
    if info:
        lines += [info, ""]
    head = ["core", "design", "top"] + [c for c, _ in COLUMNS[2:]] + (["against the record"] if verdicts else [])
    lines.append("| " + " | ".join(head) + " |")
    lines.append("|" + "|".join(["---"] * 4 + ["---:"] * 8 + (["---"] if verdicts else [])) + "|")
    for r in rows:
        c = cells(r)
        lines.append("| " + " | ".join([c[0], r["title"], f"`{c[1]}`"] + c[2:] +
                                       ([verdicts[r["name"]][0]] if verdicts else [])) + " |")
    t = totals(rows)
    lines.append("| " + " | ".join([f"**{t[0]}**", "", ""] + t[2:] + ([""] if verdicts else [])) + " |")
    failed = failures(rows)
    if failed:
        lines += ["", "Not checked:", ""] + ["- " + f.strip() for f in failed]
    for name, diff in (diffs or {}).items():
        if diff is None:
            lines += ["", f"### {name}: no record", "", f"`test/checkrtl_regression/expected/{name}.json` does not exist."]
        elif diff:
            shown = [line for d in diff for line in d.split("\n")]
            lines += ["", f"### {name}: different from the record", "", "```"] + shown[:limit] + \
                ([f"... {len(shown) - limit} more lines in {name}/diff.txt of the artifact"] if len(shown) > limit else []) + ["```"]
    return "\n".join(lines) + "\n"


def rules_table(rows):
    """Violations per rule, the rules that fire most first."""
    ok = [r for r in rows if r["status"] == "ok"]
    total = {}
    for r in ok:
        for rule, n in r["rules"].items():
            total[rule] = total.get(rule, 0) + n
    rules = sorted(total, key=lambda x: (-total[x], x))
    lines = ["| core | " + " | ".join(rules) + " |", "|---|" + "---:|" * len(rules)]
    for r in ok:
        lines.append(f"| {r['name']} | " + " | ".join(f"{r['rules'][x]:,}" if x in r["rules"] else "" for x in rules) + " |")
    lines.append("| **total** | " + " | ".join(f"{total[x]:,}" for x in rules) + " |")
    return "\n".join(lines) + "\n"


# --------------------------------------------------------------------------
# Selection: memory, and the nightly rotation
# --------------------------------------------------------------------------
def fits(core, recorded, max_mb):
    old = recorded.get(core["name"])
    return not (max_mb and old and old.get("peak_mb", 0) > max_mb)


def plan(cores, recorded, max_mb, nights):
    """Split the cores that fit in max_mb over `nights` nights of about equal
    recorded run time: the longest first, each to the lightest night."""
    def seconds(core):
        old = recorded.get(core["name"], {})
        s = (old.get("elab_s") or 0) + (old.get("check_s") or 0)
        return s if s else UNKNOWN_SECONDS
    eligible = sorted((c for c in cores if fits(c, recorded, max_mb)), key=lambda c: (-seconds(c), c["name"]))
    bins = [[] for _ in range(nights)]
    load = [0.0] * nights
    for core in eligible:
        i = load.index(min(load))
        bins[i].append(core)
        load[i] += seconds(core)
    return bins, load, [c for c in cores if not fits(c, recorded, max_mb)]


DAYS = ["Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"]


def plan_text(cores, recorded, max_mb, nights):
    bins, load, left = plan(cores, recorded, max_mb, nights)
    lines = []
    for i, night in enumerate(bins):
        label = DAYS[i] if nights == 7 else f"night {i + 1}"
        lines.append(f"- {label} (about {load[i] / 60:.0f} min): " + ", ".join(c["name"] for c in night))
    if left:
        lines.append(f"- not on a hosted runner (recorded peak over {max_mb:,} MB): " +
                     ", ".join(f"{c['name']} ({recorded[c['name']]['peak_mb'] / 1024:.0f} GB)" for c in left))
    return "\n".join(lines)


# --------------------------------------------------------------------------
def git_commit():
    try:
        return subprocess.run(["git", "rev-parse", "--short", "HEAD"], cwd=ROOT, capture_output=True,
                              text=True).stdout.strip()
    except OSError:
        return ""


def machine():
    mem = 0
    try:
        with open("/proc/meminfo") as f:
            mem = int(re.search(r"MemTotal:\s+(\d+)", f.read()).group(1)) // (1 << 20)
    except (OSError, AttributeError):
        pass
    return {"threads": os.cpu_count(), "memory_gb": mem}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cores", nargs="*", help="run only these cores (none named: all)")
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "checkrtl_regression"))
    ap.add_argument("--list", action="store_true", help="print the names of the cores and exit")
    ap.add_argument("--plan", action="store_true", help="print the nightly rotation and exit")
    ap.add_argument("--max-mb", type=int, default=0,
                    help="leave out the cores whose recorded peak memory is larger (MB)")
    ap.add_argument("--night", help=f"1..--nights, or auto (today's weekday, UTC): run that night's share of the "
                                    f"cores that fit in --max-mb (default {CI_MAX_MB})")
    ap.add_argument("--nights", type=int, default=CI_NIGHTS, help=f"nights of the rotation (default {CI_NIGHTS})")
    ap.add_argument("--rules", default="-rule all", help='the rules given to checkrtl (default "-rule all")')
    ap.add_argument("--mt", default="max", help="checkrtl -mt (default max)")
    ap.add_argument("--jobs", type=int, default=1, help="cores run at once (default 1: times are then comparable)")
    ap.add_argument("--timeout", type=int, default=7200, help="seconds, for Surelog and for yosys separately")
    ap.add_argument("--fetch-timeout", type=int, default=3 * 3600, help="seconds, to fetch and generate one core")
    ap.add_argument("--mem-limit-mb", type=int, default=0,
                    help="address space limit of each tool (ulimit -v): a core that needs more fails alone")
    ap.add_argument("--fresh", action="store_true", help="elaborate again even when the UHDM of an earlier run is there")
    ap.add_argument("--max-violations", type=int, default=0, metavar="N",
                    help="keep the first N violations of each rule in the report, the record and the comparison "
                         "(default 0: all of them; the record is made with 1000)")
    ap.add_argument("--show", action="store_true", help="print the violations of each core too, one per line")
    ap.add_argument("--reports", action="store_true",
                    help="run no tool: compare (or record) the checkrtl.json files that an earlier run left in --out")
    ap.add_argument("--update", action="store_true",
                    help="record this run in test/checkrtl_regression/ instead of comparing it")
    ap.add_argument("--md", help="also write the Markdown table to this file (appended)")
    ap.add_argument("--json", action="store_true", help="print results.json on stdout too, after the table")
    args = ap.parse_args()

    with open(CORES_JSON) as f:
        cores = json.load(f)
    record = {"cores": []}
    if os.path.isfile(RECORDED_JSON):
        with open(RECORDED_JSON) as f:
            record = json.load(f)
    recorded = {r["name"]: r for r in record["cores"]}

    if args.list:
        print("\n".join(f"{c['name']:<24} {c['title']}" for c in cores))
        return
    if args.night or args.plan:
        args.max_mb = args.max_mb or CI_MAX_MB
    if args.plan:
        print(plan_text(cores, recorded, args.max_mb, args.nights))
        return

    names = [c["name"] for c in cores]
    unknown = [c for c in args.cores if c not in names]
    if unknown:
        sys.exit(f"unknown core(s): {', '.join(unknown)} (--list prints the names)")
    selected = [c for c in cores if not args.cores or c["name"] in args.cores]
    if args.night:
        night = datetime.datetime.now(datetime.timezone.utc).weekday() % args.nights + 1 \
            if args.night == "auto" else int(args.night)
        if not 1 <= night <= args.nights:
            sys.exit(f"--night: 1 to {args.nights}, or auto")
        bins, _, _ = plan(cores, recorded, args.max_mb, args.nights)
        tonight = {c["name"] for c in bins[night - 1]}
        selected = [c for c in selected if c["name"] in tonight]
        print(f"night {night} of {args.nights}: {', '.join(c['name'] for c in selected)}\n", flush=True)
    elif args.max_mb and not args.cores:
        left = [c for c in selected if not fits(c, recorded, args.max_mb)]
        selected = [c for c in selected if fits(c, recorded, args.max_mb)]
        if left:
            print(f"left out (recorded peak over {args.max_mb:,} MB): {', '.join(c['name'] for c in left)}\n", flush=True)
    if not selected:
        sys.exit("no core to run")
    for tool in (SURELOG, YOSYS, UHDM_PLUGIN, CHECKRTL_PLUGIN):
        if not os.path.exists(tool):
            sys.exit(f"missing {tool}: build the project first")

    args.out = os.path.abspath(args.out)
    os.makedirs(args.out, exist_ok=True)
    args.print_lock = threading.Lock()
    args.cwd_for_surelog = None
    args.found, args.texts, args.diffs = {}, {}, {}
    signal.signal(signal.SIGTERM, stop_tools)
    signal.signal(signal.SIGHUP, stop_tools)
    try:
        with cf.ThreadPoolExecutor(max(1, args.jobs)) as pool:
            rows = list(pool.map(lambda c: run_core(c, args, recorded), selected))
    except KeyboardInterrupt:
        stop_tools()
        raise

    verdicts = None if args.update else {r["name"]: verdict(r, args.diffs[r["name"]], load_expected(r["name"]))
                                         for r in rows}
    run = {"date": datetime.date.today().isoformat(), "commit": git_commit(), "machine": machine(),
           "checkrtl": f"{args.rules} -mt {args.mt}", "max_violations": args.max_violations, "cores": rows}
    with open(os.path.join(args.out, "results.json"), "w") as f:
        json.dump(run, f, indent=1)
        f.write("\n")
    table = markdown(rows, verdicts, "checkrtl on the top cores",
                     f"`checkrtl {run['checkrtl']}`, commit {run['commit']}, {run['machine']['threads']} threads, "
                     f"{run['machine']['memory_gb']} GB. Times in seconds of wall clock, memory as the peak "
                     f"resident size in MB." +
                     (f" The first {args.max_violations:,} violations of each rule are compared."
                      if args.max_violations else ""), diffs=None if args.update else args.diffs)
    for path, mode in ((os.path.join(args.out, "results.md"), "w"), (args.md, "a")):
        if path:
            with open(path, mode) as f:
                f.write(table)

    print("\n" + text_table(rows, verdicts))
    failed = failures(rows)
    if failed:
        print("\nNot checked:\n" + "\n".join(failed))
    print(f"\nJSON: {os.path.join(args.out, 'results.json')}   logs and reports: {args.out}/<core>/")
    if args.json:
        print(json.dumps(run, indent=1))

    if args.update:
        update_record(cores, record, run, rows, args.found)
        return
    wrong = [n for n, v in verdicts.items() if v[1]]
    if wrong:
        sys.exit(f"\n{len(wrong)} core(s) are not as recorded: {', '.join(wrong)}\n"
                 f"(each difference is printed above and in <out>/<core>/diff.txt; when it is the intended one, "
                 f"record it with --update)")
    print(f"\nall {len(rows)} core(s) are as recorded")


def update_record(cores, record, run, rows, found):
    """Put this run's rows in the record, in the order of cores.json, write
    the readable form beside it and the violations of each core in expected/."""
    sizes = {name: write_expected(f) for name, f in found.items()}
    names = {c["name"] for c in cores}
    for stale in sorted(os.listdir(EXPECTED)):
        if stale.endswith(".json") and stale[:-5] not in names:
            os.remove(os.path.join(EXPECTED, stale))
    total = sum(os.path.getsize(os.path.join(EXPECTED, f)) for f in os.listdir(EXPECTED))
    print(f"\nrecorded {len(sizes)} core(s) in {os.path.relpath(EXPECTED, ROOT)}/ ({sum(sizes.values()) / 1e6:.1f} MB; "
          f"the directory: {len(os.listdir(EXPECTED))} files, {total / 1e6:.1f} MB), the table in "
          f"{os.path.relpath(RECORDED_JSON, ROOT)} and {os.path.relpath(RECORDED_MD, ROOT)}")
    for name, size in sorted(sizes.items(), key=lambda x: -x[1]):
        if size > EXPECTED_FILE_LIMIT:
            print(f"  LARGE: {name}.json is {size / 1e6:.1f} MB" +
                  ("" if run["max_violations"] else " (--max-violations 1000 is what the record is made with)"))
    merged = {r["name"]: r for r in record["cores"]}
    for r in rows:
        r = dict(r)
        r["date"], r["commit"] = run["date"], run["commit"]
        r.pop("elab_reused", None)
        merged[r["name"]] = r
    record = {"machine": run["machine"], "checkrtl": run["checkrtl"], "max_violations": run["max_violations"],
              "cores": [merged[c["name"]] for c in cores if c["name"] in merged]}
    with open(RECORDED_JSON, "w") as f:
        json.dump(record, f, indent=1)
        f.write("\n")
    recorded = {r["name"]: r for r in record["cores"]}
    dates = sorted({r["date"] for r in record["cores"]})
    with open(RECORDED_MD, "w") as f:
        f.write("# checkrtl on the top cores: recorded results\n\n"
                "Written by `test/checkrtl_regression.py --update`; do not edit. "
                "The same data, with the details of each failure, is in `results.json`.\n\n")
        f.write(markdown(record["cores"], info=(
            f"`checkrtl {record['checkrtl']}`, {record['machine']['threads']} threads, "
            f"{record['machine']['memory_gb']} GB, runs of {dates[0]}"
            + (f" to {dates[-1]}" if len(dates) > 1 else "") +
            ". Times in seconds of wall clock (Surelog for the elaboration; `read_uhdm`, `hierarchy` and "
            "`checkrtl` for the check), memory as the peak resident size in MB.")))
        f.write("\n## Violations per rule\n\n" + rules_table(record["cores"]))
        f.write(f"\n## The recorded violations\n\n`expected/<core>.json`: {len(os.listdir(EXPECTED))} files, "
                f"{total / 1e6:.1f} MB" + (f", the first {record['max_violations']:,} violations of each rule"
                                           if record["max_violations"] else "") +
                ". A run is compared with them, and any difference fails it.\n")
        f.write(f"\n## Nightly rotation\n\nThe cores whose peak is under {CI_MAX_MB:,} MB, over {CI_NIGHTS} nights "
                f"(`--plan`):\n\n" + plan_text(cores, recorded, CI_MAX_MB, CI_NIGHTS) + "\n")


if __name__ == "__main__":
    main()
