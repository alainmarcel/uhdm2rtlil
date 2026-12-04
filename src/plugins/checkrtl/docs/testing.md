# checkrtl: Tests and sweeps

[Back to the checkrtl README](../README.md)

- [Sweep over the repository's tests](#sweep-over-the-repositorys-tests)
- [Large cores](#large-cores)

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
