# checkrtl: Tests and sweeps

[Back to the checkrtl README](../README.md)

- [Sweep over the repository's tests](#sweep-over-the-repositorys-tests)
- [Large cores](#large-cores)
- [Regression on the top cores](#regression-on-the-top-cores)

## Sweep over the repository's tests

```
cd test && python3 checkrtl_sweep.py --jobs 16     # writes build/checkrtl_sweep/
python3 checkrtl_sweep.py --report-only            # print the last run again
```

For each test it runs Surelog, `read_uhdm`, `hierarchy -check`, `checkrtl
-json` and Yosys `check`, then `flatten; proc; check` as a second opinion on
loops, without writing into the test directories. It then
compares each finding with the RTL source by text (is the identifier assigned,
is it named more than once, is it a loop variable) to rank findings for a
human, and records where `checkrtl` and `check` disagree.

Outputs: `results.tsv` (one line per test), `findings.jsonl` (one line per
finding, with the cross-check fields), `summary.txt`.

The sweep checks itself too. Every test directory has a `checkrtl.expected`:
the report `checkrtl` prints for that design. With `--strict`, a test whose
report differs fails, and the differences are written to
`build/checkrtl_sweep/deviations.txt`. Look at them; if the new reports are
right, record them, and if not, fix the code:

```
python3 checkrtl_sweep.py --strict                          # run and compare
python3 checkrtl_sweep.py --report-only --update-expected   # accept the last run
```

A change to the frontend that changes what a design looks like in RTLIL can
change a report: the same rule applies.

`.github/workflows/checkrtl.yml` runs the unit tests and then the sweep with
`--strict` on every push to main and on pull requests that touch the sources
or the tests. It fails when `checkrtl` crashes or times out on a design, when
a report is not the expected one, or when its loops or multiple drivers and
Yosys's differ on a test that `test/checkrtl_sweep_expected.txt` does not
list.

## Large cores

`test/checkrtl_cores.py` runs every rule on a few large designs, each with
its own directory under `test/checkrtl_cores/`: a `config.json` (top module,
file list, and optionally Surelog flags, a constraint file and a waiver
file) and the report the run must produce, `checkrtl.expected`. It prints
the wall-clock time and peak memory of Surelog and of the yosys run
(`read_uhdm`, `hierarchy`, `checkrtl -mt max`), and fails when a report is
not the expected one; `--update` records the new reports. The workflow
`checkrtl-cores.yml` runs it every night.

| Core | Surelog | read + check | Findings |
|---|---|---|---|
| OpenTitan Earlgrey, `top_earlgrey` (7,891 instances, 77,900 flip-flop bits), with `earlgrey.sdc` and `waivers.json` | 14 s, 1.7 GB | 41 s, 2.6 GB | 1,368, and 1,168 waived |
| BlackParrot, `bp_unicore` | 47 s, 7.7 GB | 64 s, 6.1 GB | 707 |

(32 threads, 2026-12-02.) The Earlgrey waiver file is an example of waivers
by source: ten waivers cover 1,168 findings (the data and the Gray-coded
pointers of the asynchronous FIFOs, static configuration registers, values
held by a handshake).

## Regression on the top cores

`test/checkrtl_regression.py` runs `checkrtl -rule all` on the top module of
every core the repository sweeps, compares the violations of each core with
the recorded ones and fails on any difference, and reports what the run
costs in time and memory.

### The cores

`test/checkrtl_regression/cores.json` has one entry per core, of one of five
kinds:

| Kind | Sources | Examples |
|---|---|---|
| `test` | a test directory of the repository | Ibex, rp32 |
| `cva6` | `test/cva6_equiv`, one configuration package | the four CVA6 configurations |
| `core` | a directory of `test/checkrtl_cores`, with its constraint and waiver files | Earlgrey and BlackParrot from the Surelog submodule |
| `chip` | a chip fetched at a pinned commit, with the file list of `test/caliptra_chip` or `test/pavona_chips` | Caliptra, Pavona Egret and Dragonfly |
| `ext` | one module of a family of `test/ext_ip`: the repository is fetched at the commit of the family's manifest (and its RTL generated, for the Chisel, SpinalHDL and Bender families), and `ext_flow.py --uhdm-only` builds the source closure of the module and runs Surelog | VeeR, BlackParrot, BOOM, XiangShan, OpenPiton, the PULP libraries |

To add a core, add an entry; for an `ext` core, the family and the module.
`"blackboxes": true` keeps the cells the design does not define (a technology
clock gate, a macro) as black boxes, where the run otherwise stops on them.

### A run

```
python3 test/checkrtl_regression.py [core ...] --max-violations 1000 [--jobs N] [--fresh] [--out DIR]
```

For each core: fetch, Surelog, then yosys with `read_uhdm`, `hierarchy
-check -top <top>` and `checkrtl -rule all -mt max -json`. The UHDM of an
earlier run is reused unless `--fresh` is given (the elaboration cost shown
is then the recorded one, marked `*`). `--rules` changes the rules, `--mt`
the threads, `--timeout` the limit of each step, and `--mem-limit-mb` puts an
address-space limit on each tool, so that a core that needs more memory than
the machine has fails alone.

`--max-violations N` keeps the first `N` violations of each rule, in the
order of module, signal and location: in the printed report (it is passed
to `checkrtl -max-violations`), in the record and in the comparison. The
counts are always complete. It is off by default, and every violation is
then kept. The record is made with `--max-violations 1000`, and the nightly
workflow runs with it; a run without it is compared on the first 1000 too.

On stdout, a line per core as it finishes, with every difference from the
record under it, then the table. `--show` also prints the violations of each
core, one per line with the checker's sentence:

```
core      top               status  flip-flop bits  violations  waived  elab s  elab MB  check s  check MB  against the record
--------  ----------------  ------  --------------  ----------  ------  ------  -------  -------  --------  ------------------
ibex      ibex_top          ok               2,050         367       0       2      361        0       128  same
veer-el2  el2_veer_wrapper  ok              22,892       1,232       0       9    1,320       13     2,732  same
--------  ----------------  ------  --------------  ----------  ------  ------  -------  -------  --------  ------------------
2 of 2 checked                              24,942       1,599       0      11    1,320       13     2,732
```

`elab` is Surelog; `check` is the yosys process (`read_uhdm`, `hierarchy`,
`checkrtl`); the memory is the peak resident size of the process. In
`<out>/results.json` each core also has the violations of each rule, the
modules, instances and clock domains, the time of `checkrtl` alone, and the
reason of a failure. `--json` prints that file on stdout after the table,
`--md FILE` appends the table in Markdown to a file. `<out>/<core>/` keeps
`checkrtl.report`, `checkrtl.json`, `yosys.log`, `surelog.log` and
`diff.txt`, the differences from the record.

The largest cores need 20 to 40 GB (the Surelog elaboration of the
XiangShan top, the check of Caliptra): run a full sweep on a machine that
has them, and under a memory guard.

### The record

`test/checkrtl_regression/` holds the record of a full local run:

| File | Content |
|---|---|
| `expected/<core>.json` | the violations of the core: the total, the count of each rule and, for the first 1000 of each rule, the kind, the module, the signal and the source location, one per line, with its measure when it has one; the DFT score of the design (`dft_score`). For a core that is not checked, its status |
| `results.json`, `results.md` | the table of the recording run, with the DFT score of each core, the times and the peak memory; `results.md` also has the violations per rule, the size of `expected/` and the nightly rotation |

A violation is recorded without its sentence and with what does not move
from one run to the next: the module without its parameter values, a
generated name without its serial number, the source file without its
directory.

A violation that states a measure is recorded with it, after the location:

| Rule, kind | Recorded |
|---|---|
| `testability`, `controllability` | `3.6e-08, SCOAP 2 for a 0 and inf for a 1`: the measure, and SCOAP's two counts |
| `testability`, `observability` | `0.0007, SCOAP 20` |
| `dftscore`, `module` | `score 13, rank 1 of 29, 15 of 15 flip-flop bits are off scan (dftclk 15, dftrst 0, dftx 0), controllability 0.42, observability 0.10` |
| `dftscore`, `design` | `score 38, scan 0.00 (4 of 2050 bits), controllability 0.94, observability 0.56, modules 29` |

The measures are read from the checker's sentence (`VALUES` in the script);
a sentence it cannot read ends the run, so that a change of wording is not
a silent loss of the record.

Every run checks itself against `expected/`. Any difference is an error,
and the run prints each one, then exits with code 1:

```
ok   ibex: 367 violations, elaboration 2 s 361 MB, check 0 s 130 MB
     DIFFERENT from test/checkrtl_regression/expected/ibex.json:
       + depth [path] ibex_controller.ctrl_fsm_cs [0]  ibex_controller.sv:117.14-117.25
             the longest combinational path into this register is 67 levels deep (limit 40); ...
       - depth [path] ibex_controller.ctrl_fsm_ns [0]  ibex_controller.sv:117.14-117.25
       unused: 24 -> 25 violations
       DFT score: 38 -> 30
       ~ testability [controllability] ibex_alu.adder_op_a_shift3  ibex_alu.sv:50.16-50.33
             3.6e-08, SCOAP 2 for a 0 and inf for a 1  ->  4e-09, SCOAP 2 for a 0 and inf for a 1
```

`+` is a violation the record does not have (with the checker's sentence),
`-` one that the run no longer reports, `~` one whose measure moved (the
recorded one, then the run's). The other lines are a count, the top
or the status that changed. The last column of the table says, per core:

| | |
|---|---|
| `same` | checked, the same violations |
| `DIFFERENT: N violations` | checked, with `N` lines `+` or `-` |
| `DIFFERENT: N violations, M measures` | the same, and `M` lines `~` |
| `DIFFERENT: checked (was: ...)` | checked, and recorded as failing: record it |
| `known failure` | fails, and is recorded with that status |
| `REGRESSION` | fails, and is recorded as checked or with another status |
| `NO RECORD` | the core has no file in `expected/` |

When a rule has more violations than are kept, a violation that appears
pushes the last kept one out of the list, which then shows as a `-` line;
the run says so under the rule.

`--update` records the run instead of comparing it (the cores that were not
run keep their record), writes `results.md` again and prints the size of
what it wrote, with a warning for a file over 2 MB. The 68 files are 9.5 MB
with 1000 violations per rule; they would be about 55 MB with all of them
(BOOM has 112,000 violations, the generated XiangShan top 177,000), so
record with `--max-violations 1000`. `--reports` runs no tool and compares
or records the `checkrtl.json` files an earlier run left in `--out`: it is
how to record again after a change of the recorded format. Times and memory
are those of the machine of the run, so update the record from one machine.

### The nightly workflow

`.github/workflows/checkrtl-regression.yml` builds the project once, then
runs the script on a hosted runner (16 GB). Only the cores whose recorded
peak is under 10 GB run there (`--max-mb`; the margin is for the address
space, which the workflow limits to 15 GB with `--mem-limit-mb` so that a
core that grew fails alone); they are split over seven nights
of about equal recorded run time, the longest cores first, each to the
lightest night, so that a week covers them all:

```
python3 test/checkrtl_regression.py --plan           # the rotation
python3 test/checkrtl_regression.py --night auto     # tonight's share
python3 test/checkrtl_regression.py --night 3        # Wednesday's
```

The table of the night is in the job summary, and `results.json`, the
reports, the differences and the logs are kept as an artifact. The job
fails on any difference from the record, and the summary lists each one. It can also be started by hand, for named
cores, for one night or for the seven at once (`night: all`, one job per
night), and called from another workflow (`workflow_call`) with the same
inputs. The cores that do not fit a hosted runner are listed at the end of
`results.md`; they are run from a workstation.
