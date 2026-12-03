#!/usr/bin/env python3
"""Run the checkrtl plugin on a few large cores, and say what it costs.

The cores are the directories of test/checkrtl_cores/.  Each has

  config.json           {"top": ..., "filelist": ..., "surelog_flags": [...],
                       "sdc": ..., "waivers": ...}   (the last three optional)
  <filelist>          the Surelog file list; @ROOT@ is the repository
  <sdc>               the constraints of the design (checkrtl -sdc)
  <waivers>           the accepted findings (checkrtl -waivers)
  checkrtl.expected   the report the run must produce

For each core:

  1. surelog -parse ... -top <top> -f <filelist>   -> UHDM, under <out>/<core>/
  2. yosys: read_uhdm; hierarchy -check -top <top>;
            checkrtl -mt max [-sdc ...] [-waivers ...] -json ...

and the wall-clock time and peak memory of each step are measured.

Like the other checkrtl tests, a core checks itself: the run fails when
Surelog or yosys fails, or when the report is not the one in
checkrtl.expected.  The difference is printed; look at it, then fix the code
(or the waivers), or record the new report with --update.

Nothing is written into the test directories without --update.

  test/checkrtl_cores.py [--update] [--cores earlgrey ...] [--out DIR] [--mt N]
"""
import argparse
import difflib
import json
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from checkrtl_sweep import normalized_report, without_clean_list  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CORES = os.path.join(ROOT, "test", "checkrtl_cores")
SURELOG = os.path.join(ROOT, "build", "third_party", "Surelog", "bin", "surelog")
YOSYS = os.path.join(ROOT, "out", "current", "bin", "yosys")
UHDM_PLUGIN = os.path.join(ROOT, "build", "uhdm2rtlil.so")
CHECKRTL_PLUGIN = os.path.join(ROOT, "build", "checkrtl.so")


def timed(cmd, log, timeout, cwd):
    """Run cmd; return (exit code, seconds, peak resident memory in MB)."""
    stats = log + ".time"
    with open(log, "w") as out:
        try:
            code = subprocess.run(["/usr/bin/time", "-f", "%e %M", "-o", stats] + cmd, stdout=out,
                                  stderr=subprocess.STDOUT, timeout=timeout, cwd=cwd).returncode
        except subprocess.TimeoutExpired:
            return -1, float(timeout), 0.0
    try:
        with open(stats) as f:
            seconds, kb = f.read().split()[-2:]
        return code, float(seconds), int(kb) / 1024.0
    except (OSError, ValueError):
        return code, 0.0, 0.0


def run_core(name, out, mt, timeout, update):
    """Returns (ok, row for the summary)."""
    src = os.path.join(CORES, name)
    with open(os.path.join(src, "config.json")) as f:
        core = json.load(f)
    work = os.path.join(out, name)
    os.makedirs(work, exist_ok=True)
    row = {"core": name}

    filelist = os.path.join(work, "files.f")
    with open(os.path.join(src, core["filelist"])) as f:
        text = f.read().replace("@ROOT@", ROOT)
    with open(filelist, "w") as f:
        f.write(text)

    # No `-d uhdm`: the text dump of a design this size takes many minutes.
    cmd = [SURELOG, "-parse", "-nobuiltin", "-nocache", "-DSYNTHESIS", "-sv"] + core.get("surelog_flags", []) + \
          ["-top", core["top"], "-f", filelist, "-o", work]
    uhdm = os.path.join(work, "slpp_all", "surelog.uhdm")
    if os.path.isfile(uhdm):
        os.remove(uhdm)
    code, row["surelog_s"], row["surelog_mb"] = timed(cmd, os.path.join(work, "surelog.log"), timeout, work)
    # Surelog exits with an error code when the design has an error of its
    # own (Earlgrey: a variable driven twice in hmac.sv, which checkrtl
    # reports too) and still writes the database: that is what counts.
    if not os.path.isfile(uhdm):
        print(f"FAIL {name}: surelog exit {code} (see {work}/surelog.log)")
        return False, row

    check = f"checkrtl -mt {mt}"
    for key, option in (("sdc", "-sdc"), ("waivers", "-waivers")):
        if key in core:
            check += f" {option} {os.path.join(src, core[key])}"
    check += f" -json {os.path.join(work, 'checkrtl.json')}"
    script = os.path.join(work, "run.ys")
    with open(script, "w") as f:
        f.write(f"plugin -i {UHDM_PLUGIN}\nplugin -i {CHECKRTL_PLUGIN}\nread_uhdm {uhdm}\n"
                f"hierarchy -check -top {core['top']}\n{check}\n")
    log = os.path.join(work, "yosys.log")
    code, row["yosys_s"], row["yosys_mb"] = timed([YOSYS, "-q", "-l", log, "-s", script],
                                                  os.path.join(work, "yosys.out"), timeout, src)
    if code != 0:
        print(f"FAIL {name}: yosys exit {code} (see {log})")
        return False, row
    try:
        with open(os.path.join(work, "checkrtl.json")) as f:
            summary = json.load(f)["summary"]
        row["violations"], row["waived"] = summary["violations"], summary["waived"]
    except (OSError, ValueError, KeyError):
        pass
    # The time of the passes, as yosys counts it: "78% 1x checkrtl (45 sec)".
    with open(log, errors="replace") as f:
        log_text = f.read()
    for line in log_text.splitlines():
        if line.startswith("Time spent:"):
            row["passes"] = line[len("Time spent:"):].strip()

    actual = normalized_report(log_text)
    with open(os.path.join(work, "checkrtl.report"), "w") as f:
        f.write(actual)
    expected_path = os.path.join(src, "checkrtl.expected")
    if update:
        with open(expected_path, "w") as f:
            f.write(actual)
        print(f"UPDATED {name}")
        return True, row
    expected = ""
    if os.path.isfile(expected_path):
        with open(expected_path) as f:
            expected = without_clean_list(f.read())
    if actual != expected:
        diff = list(difflib.unified_diff(expected.splitlines(), actual.splitlines(), "expected", "actual", n=1, lineterm=""))
        print(f"FAIL {name}: the report is not the one in test/checkrtl_cores/{name}/checkrtl.expected")
        print("\n".join(diff[:200]))
        if len(diff) > 200:
            print(f"... {len(diff) - 200} more lines ({work}/checkrtl.report has the report)")
        return False, row
    print(f"PASS {name}")
    return True, row


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "checkrtl_cores"))
    ap.add_argument("--cores", nargs="*", help="run only these cores (none named: all)")
    ap.add_argument("--mt", default="max", help="checkrtl -mt (default max)")
    ap.add_argument("--timeout", type=int, default=3600, help="seconds, for surelog and for yosys separately")
    ap.add_argument("--update", action="store_true", help="record the reports as the expected ones")
    args = ap.parse_args()
    args.out = os.path.abspath(args.out)
    os.makedirs(args.out, exist_ok=True)
    names = sorted(d for d in os.listdir(CORES) if os.path.isfile(os.path.join(CORES, d, "config.json")))
    if args.cores:
        unknown = [c for c in args.cores if c not in names]
        if unknown:
            sys.exit(f"unknown core(s): {', '.join(unknown)} (there are: {', '.join(names)})")
        names = args.cores
    if not names:
        sys.exit(f"no core in {CORES}")
    rows, failed = [], []
    for name in names:
        ok, row = run_core(name, args.out, args.mt, args.timeout, args.update)
        rows.append(row)
        if not ok:
            failed.append(name)

    def cell(row, key, fmt):
        return fmt.format(row[key]) if key in row else "-"

    print("\n| core | Surelog | read_uhdm + hierarchy + checkrtl | violations | waived |")
    print("|---|---|---|---|---|")
    for row in rows:
        print(f"| {row['core']} | {cell(row, 'surelog_s', '{:.0f} s')}, {cell(row, 'surelog_mb', '{:.0f} MB')} "
              f"| {cell(row, 'yosys_s', '{:.0f} s')}, {cell(row, 'yosys_mb', '{:.0f} MB')} "
              f"| {cell(row, 'violations', '{}')} | {cell(row, 'waived', '{}')} |")
    for row in rows:
        if "passes" in row:
            print(f"\n{row['core']}: {row['passes']}")
    with open(os.path.join(args.out, "summary.json"), "w") as f:
        json.dump(rows, f, indent=1)
    if failed:
        sys.exit(f"\n{len(failed)} core(s) failed: {', '.join(failed)}")


if __name__ == "__main__":
    main()
