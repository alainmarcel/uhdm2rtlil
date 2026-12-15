# uhdm2rtlil: a mixed-language SystemVerilog + VHDL frontend for Yosys

**Gates** (every PR + nightly) — a PR lands only on a clean run:

[![CI](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/ci.yml) [![Regression (sharded)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/regression-sharded.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/regression-sharded.yml) [![Frontend matrix](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/frontend-matrix.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/frontend-matrix.yml)

**IP sweeps** (every other day; half of them on odd days, half on even days) — one badge per sweep workflow, in the order [docs/supported_ip.md](docs/supported_ip.md) lists them; each links to its per-module report:

[![ibex](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-ibex.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-ibex.yml) [![rp32](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-rp32.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-rp32.yml) [![fx68k](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-fx68k.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-fx68k.yml) [![scr1](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-scr1.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-scr1.yml) [![rggen](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-rggen.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-rggen.yml) [![veer-eh1](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-veer-eh1.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-veer-eh1.yml) [![tnoc](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-tnoc.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-tnoc.yml) [![wireguard-fpga](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-wireguard-fpga.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-wireguard-fpga.yml) [![veer-el2](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-veer-el2.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-veer-el2.yml) [![veer-eh2](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-veer-eh2.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-veer-eh2.yml) [![rsd](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-rsd.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-rsd.yml) [![black-parrot](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-black-parrot.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-black-parrot.yml) [![opentitan](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-opentitan.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-opentitan.yml) [![pavona](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-pavona.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-pavona.yml) [![cva6](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-cva6.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-cva6.yml) [![cva6 flavours](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-cva6-flavours.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-cva6-flavours.yml) [![caliptra](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-caliptra.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-caliptra.yml) [![xiangshan core](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-xiangshan.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-xiangshan.yml) [![external IP](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-ext.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-ext.yml) [![sv-tests](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-sv-tests.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-sv-tests.yml) [![sv-synth-tests](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-sv-synth-tests.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-sv-synth-tests.yml) [![sv-yosys-issues](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-sv-yosys-issues.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-sv-yosys-issues.yml) [![sv-elab-issues](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-sv-elab-issues.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-sv-elab-issues.yml) [![slang-issues](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-slang-issues.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-slang-issues.yml) [![vhdl](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-vhdl.yml/badge.svg?branch=main)](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/sweep-vhdl.yml)

A Yosys frontend for **SystemVerilog, VHDL and mixed-language designs**.
[Surelog](https://github.com/chipsalliance/Surelog) parses and elaborates both
languages into one model, UHDM (Universal Hardware Data Model), and this
plugin imports it into Yosys RTLIL (Register Transfer Level Intermediate
Language): a VHDL entity can instantiate a SystemVerilog module and the other
way round, and both come out of the same read as one netlist.  The goal is
post-synthesis (gate-level) netlists that match RTL simulation, with
Verilator as the golden reference for SystemVerilog and GHDL for VHDL.

## Supported language standards

| Language | Standard | Status |
|---|---|---|
| SystemVerilog | the synthesizable subset of **IEEE 1800-2023**, including the constructs new in 2023 (soft packed unions, tolerance ranges in `inside`) | mature: every processor core and IP family in [docs/supported_ip.md](docs/supported_ip.md) is swept every other day, plus the chipsalliance sv-tests suite |
| VHDL | **IEEE 1076-2019** (VHDL-2019, and so VHDL-2008 and earlier), with the IEEE libraries (`std_logic_1164`, `numeric_std`, `fixed_pkg`, `float_pkg`, `math_real`, ...) precompiled | alpha, in active development: Surelog's VHDL test suites (GHDL, NVC, VESTs, the IEEE packages: 13,172 cases) run through the reader every other day |
| Mixed | VHDL and SystemVerilog in one design, instantiating each other in either direction | alpha, as VHDL |

The VHDL synthesizable core reads today: clocked processes (sensitivity-list
and `wait until` forms, asynchronous and VHDL-2008 bare-condition resets),
records, arrays, generics, generate statements, the VHDL-only operators
(`mod`, `rol`/`ror`, `sla`/`sra`, `??`, the matching relationals), value
selections such as `to_unsigned(n, 32)(31 downto 16)`, and the IEEE
conversion functions.  The open gaps are tracked in
[test/VHDL/expected.txt](test/VHDL/expected.txt), and the VHDL section of
[CLAUDE.md](CLAUDE.md) describes how each shape is lowered.

> ### ✅ Every result is verified
> Nothing here is counted as "working" on a read-only or vacuous pass. Every
> synthesized netlist is proven correct by **formal equivalence** — Yosys
> `equiv_induct` plus a sound **SAT-from-reset miter** against the Yosys
> Verilog-frontend golden — **and/or** by **high-activity randomized Verilator
> co-simulation** against the original RTL. A SAT miter also adjudicates every
> divergence so an inductive-proof gap is never mistaken for a real bug.  VHDL
> has no Yosys golden, so a VHDL test is proven against **GHDL**'s own
> synthesis of the same source, and GHDL's simulator settles any disagreement.
> See **[docs/verification.md](docs/verification.md)**.

## Quick Start

`SystemVerilog (.sv) / VHDL (.vhd) → [Surelog] → UHDM → [UHDM Frontend] → RTLIL → [Yosys] → Netlist`

Two components: **Surelog** parses and elaborates SystemVerilog and VHDL into UHDM, and
the **UHDM Frontend** (this repository, `src/frontends/uhdm/`) imports the
elaborated model into Yosys RTLIL.  The plugin adds two Yosys commands,
`read_sv` (in-process Surelog compile, recommended) and `read_uhdm` (a
pre-generated `.uhdm` file):

```bash
git clone --filter=blob:none --sparse https://github.com/chipsalliance/uhdm2rtlil.git && cd uhdm2rtlil
make checkout                         # sources and submodules, without the tests
git config core.hooksPath .githooks
make                                  # Surelog, Yosys (+ read_slang) and the plugin
# synthesize one of the regression tests (any .sv works the same way)
./out/current/bin/yosys -m build/uhdm2rtlil.so -p "read_sv -parse -nobuiltin test/simple_counter/dut.sv; synth -top simple_counter"
# VHDL is read the same way
./out/current/bin/yosys -m build/uhdm2rtlil.so -p "read_sv -parse test/vhdl_counter/dut.vhd; synth -top vhdl_counter"
# and so is a mixed design: a SystemVerilog top instantiating a VHDL entity
./out/current/bin/yosys -m build/uhdm2rtlil.so -p "read_sv -parse test/vhdl_mixed/pkg.vhd test/vhdl_mixed/vreg.vhd test/vhdl_mixed/top.sv; synth -top sv_top"
```

Prerequisites (GCC ≥ 11, CMake 3.28–3.31, Verilator 5.x) and the full command
reference are in [docs/getting_started.md](docs/getting_started.md).

## Documentation

| | |
|---|---|
| [Getting started](docs/getting_started.md) | prerequisites, build, `read_sv` / `read_uhdm` usage |
| [Verification methodology & test-suite status](docs/verification.md) | formal equivalence, the SAT-from-reset miter, Verilator co-sim; the regression numbers |
| [Supported core IP](docs/supported_ip.md) | every swept core and IP family with its measured result |
| [Benchmarking](docs/benchmarking.md) | per-core co-simulation vs `read_slang`, the reference frontend's own record, the 4-frontend matrix |
| [Architecture & supported language features](docs/architecture.md) | the importer's components and the SystemVerilog / VHDL features it handles |
| [Testing](docs/testing.md) | test structure, running the suites and sweeps, known-failure lists, CI, project layout |
| [Development](docs/development.md) | adding a construct, debugging, the AI-assisted workflow, contributing |
| [Changelog](docs/recent-improvements.md) | the annotated list of landed features and fixes |
| [Test catalog](docs/test-cases.md) | every internal test, incl. the UHDM-only list |
| [sv-tests coverage](docs/sv_tests_coverage.md) | chipsalliance/sv-tests per test: read_uhdm vs read_verilog vs read_slang |
| [What `read_slang` cannot read](docs/slang_unsupported.md) · [incomplete test cases](docs/incomplete_testcases.md) | the reference frontend's failures with reproduce recipes; tests no frontend can be judged on |
| [To do: cores and IP to bring under the sweeps](docs/todo.md) | what is not swept yet, what blocks each, and how it would be swept |

## checkrtl: an RTL checker

The repository also builds `checkrtl`, a Yosys command that checks a design
after `hierarchy` and before synthesis, on what `read_uhdm` (or any other
frontend) produces. It never modifies the design.

```bash
yosys -m build/uhdm2rtlil.so -m build/checkrtl.so \
  -p "read_uhdm slpp_all/surelog.uhdm; hierarchy -check -top top; checkrtl"
```

- **Structure**: undriven, unused and multiply driven signals, combinational
  loops, inferred latches, assigned `x`, stuck registers, width mismatches,
  dead logic.
- **State machines**: states that cannot be reached, states no case item
  handles, states that are never left (deadlock), and state registers with
  no reset.
- **Clocks and resets**: clock and reset domain crossings and their
  synchronizers, reconvergence, clock gating, reset synchronizers and reset
  coding.
- **Design for test**: uncontrolled clocks and resets and unknown values in
  scan test (`-testmode`), and the least controllable and observable signals
  of every module.
- **Constraints**: a constraint file (SDC) checked against the design,
  connection rules, power domains; waivers and a JSON report.

See the [checkrtl README](src/plugins/checkrtl/README.md), which has the rule
table, an [example report](src/plugins/checkrtl/docs/example.md) and one page
per group of rules.

## Supported core IP

Upstream RTL imported verbatim and swept every other day -- formal equivalence against
`read_slang`, an opt-check for dropped drivers, and Verilator co-simulation of
both netlists against the RTL.  Results, scopes and commits are in
[docs/supported_ip.md](docs/supported_ip.md); the badges above are the sweeps.

**Total tally** (every PR runs the first two; each sweep runs every other day):

| | designs / rows | passing | measured by |
|---|---:|---:|---|
| Internal SystemVerilog and VHDL tests | 2424 | 2377 functional, 2 recorded failures (`test/failing_tests.txt`) | the regression (`run_parallel.sh`), [docs/verification.md](docs/verification.md) |
| Upstream Yosys tests | 521 | 509 functional, 12 recorded failures | the same regression |
| Sweep rows (25 workflows, each every other day) | 13032 | 9926 proven, 10406 co-sim passes (a run whose RTL never changes an output is not counted), 0 undriven — the latest passing run of each sweep (2026-12-13 to 2026-12-14), counted by `test/sweep_table.py` | the sweep reports, [docs/benchmarking.md](docs/benchmarking.md) |
| **All** | **15977** | | |

- RISC-V cores: [Ibex](https://github.com/lowRISC/ibex), [rp32](https://github.com/jeras/rp32), [Syntacore SCR1](https://github.com/syntacore/scr1), [VeeR EH1](https://github.com/chipsalliance/Cores-VeeR-EH1), [VeeR EL2](https://github.com/chipsalliance/Cores-VeeR-EL2), [RSD](https://github.com/rsd-devel/rsd), [BlackParrot](https://github.com/black-parrot/black-parrot), [Ariane CVA6](https://github.com/openhwgroup/cva6) (four configurations), [XiangShan core](https://github.com/OpenXiangShan/XiangShan) (Chisel-generated), [CVE2](https://github.com/openhwgroup/cve2), [CV32E40P](https://github.com/openhwfoundation/cv32e40p), [CV32E40X](https://github.com/openhwfoundation/cv32e40x), [CV32E40S](https://github.com/openhwfoundation/cv32e40s), [CV32E41P](https://github.com/openhwfoundation/cv32e41p), [CORE-V MCU](https://github.com/openhwfoundation/core-v-mcu), [CORE-V Wally](https://github.com/openhwgroup/cvw), [OpenC910](https://github.com/XUANTIE-RV/openc910), [OpenE906](https://github.com/XUANTIE-RV/opene906), [BOOM](https://github.com/riscv-boom/riscv-boom), [Rocket Chip](https://github.com/chipsalliance/rocket-chip), [OpenPiton](https://github.com/PrincetonUniversity/openpiton), [biRISC-V](https://github.com/ultraembedded/biriscv), [ZipCPU](https://github.com/ZipCPU/zipcpu), [Hazard3](https://github.com/Wren6991/Hazard3), [SERV](https://github.com/olofk/serv), [VexRiscv](https://github.com/SpinalHDL/VexRiscv), [NaxRiscv](https://github.com/SpinalHDL/NaxRiscv), [LiteX](https://github.com/enjoy-digital/litex)
- Other CPUs and SoCs: [fx68k](https://github.com/ijor/fx68k) (Motorola 68000), [Caliptra](https://github.com/chipsalliance/caliptra-rtl) and [caliptra-ss](https://github.com/chipsalliance/caliptra-ss), [Pavona](https://github.com/pavona/pavona) (27 IPs + 2 full chips)
- IP libraries: [OpenTitan](https://github.com/lowRISC/opentitan) (OTBN, the 44 other IP blocks and the Earlgrey chip top), [RgGen](https://github.com/rggen/rggen-sv-rtl), [TNoC](https://github.com/taichi-ishitani/tnoc), [PULP AXI](https://github.com/pulp-platform/axi) and [common_cells](https://github.com/pulp-platform/common_cells), [CVFPU](https://github.com/openhwfoundation/cvfpu), [hdl-util HDMI](https://github.com/hdl-util/hdmi), [verilog-ethernet](https://github.com/alexforencich/verilog-ethernet), [verilog-pcie](https://github.com/alexforencich/verilog-pcie), [XS-Verilog-Library](https://github.com/OpenXiangShan/XS-Verilog-Library)
- Accelerators: [NVDLA](https://github.com/nvdla/hw) (NVIDIA's deep-learning accelerator, 914 rows), [Gemmini](https://github.com/ucb-bar/gemmini) (the systolic-array GEMM accelerator as a RoCC on Rocket Chip)
- Conformance: [chipsalliance/sv-tests](https://github.com/chipsalliance/sv-tests), the LRM-chapter corpus — converted into synthesizable device-under-test form under [`test/sv_tests/`](test/sv_tests)

## Contributing

This frontend is developed with an AI coding agent, and that is how we
prefer contributions too: have your agent (Claude Code is what the project
uses; the checked-in skill
[`.claude/skills/verify-uhdm-equivalence`](.claude/skills/verify-uhdm-equivalence/SKILL.md)
loads automatically in this repository) take a divergence from symptom to a
fully vetted fix.  A pull request is accepted on the same bar whoever wrote
it:

- **one change** -- one reader defect, one harness change, or one document;
- **a test case and/or a sweep**: a `test/<name>/` with a `dut.sv` and its
  gates (`test_structural.ys` / `test_slang_equiv.ys`) that FAILS without the
  change and passes with it, and, when the defect came from third-party RTL,
  the sweep that keeps measuring it (an entry in `test/ext_ip/<family>.json`
  or a per-core sweep);
- **vetted with the skill's verification process**: frontend workflow,
  Verilator co-sim, `equiv_induct`, the sound SAT-from-reset miter, the sweep
  row re-measured, and a green full local regression
  (`cd test && ./run_parallel.sh 6 --no-cva6`);
- a commit message that states symptom, cause, fix, test and row, and ends
  with `Prepared with the assistance of Claude Code.` (the CLA bot rejects
  other trailers).

Hand-written contributions are welcome under the same bar.  Setup, the
debug-to-fix method and the review checklist are in
[docs/development.md](docs/development.md).

## License

See `LICENSE` file for details.

## Related Projects

- [Yosys](https://github.com/YosysHQ/yosys) - Open source synthesis suite
- [Surelog](https://github.com/chipsalliance/Surelog) - SystemVerilog parser
- [UHDM](https://github.com/chipsalliance/UHDM) - Universal Hardware Data Model
- [sv-elab / yosys-slang](https://github.com/povik/yosys-slang) and [slang](https://github.com/MikePopoloski/slang) - the `read_slang` frontend used as the formal reference for SV-only designs
- [sv2v](https://github.com/zachjs/sv2v) - SystemVerilog-to-Verilog converter, the third column of the frontend matrix
- [Verilator](https://github.com/verilator/verilator) - the co-simulation engine behind every co-sim result
- Verified IP: the cores, SoCs, IP libraries and the conformance corpus listed under [Supported core IP](#supported-core-ip) above
