# Benchmarking against the reference frontends

`read_uhdm` is measured against `read_slang` (Yosys's built-in sv-elab
frontend) on every design the nightly sweeps touch, and against `sv2v` and
the native `read_verilog` on the test corpus -- the same designs, the same
checks, the same random stimulus.  The headline numbers are in the
[README](../README.md#supported-core-ip); this page is the full account: the
per-core co-simulation table, the reference frontend's own record, and the
4-frontend matrix.  Every figure is produced by a script over the run
artifacts named here, not kept by hand.

## Nightly sweeps: co-simulation per core, `read_slang` vs `read_uhdm`

Every sweep row co-simulates **both** netlists against the same RTL under the
same random stimulus, so the reference frontend is measured by the same yardstick
as this one.  The columns are disjoint counts and the arithmetic holds on every
line and in the total:

- *co-simulated* = rows whose netlist got a Verilator run at all;
  **Rows − co-simulated** = rows with no co-sim for that netlist (no ports — 514
  of the 526 sv-tests snippets — no buildable testbench, no default
  elaboration, or a formal-only instantiation row).
- `read_slang`: **co-simulated = pass + diverge + artefact / no oracle**, counted
  the same way as ours: *artefact* is a row where BOTH netlists diverge from the
  RTL identically (or the miter adjudicates the divergence), *no oracle* a row
  whose RTL is inert under Verilator -- neither is a verdict on slang -- and
  **diverge** is a row where our netlist tracks the RTL and slang's does not:
  the "bug" class of [slang_unsupported.md](slang_unsupported.md), row for row.
- `read_uhdm`: **co-simulated = pass + diverge + artefact**, where *artefact* is
  a divergence a SAT miter proved to be a simulation artefact (X-semantics,
  unique/priority-case violation stimulus), not a reader defect, and
  **diverge** is a real one.
- The rows are the rows of the README's [Supported Core IP](../README.md#supported-core-ip)
  table, in its order (the sweep links are there); the XiangShan library has its own row, so the
  External IP row is the other 40 repos and every column sums to its total.
  The script asserts both identities before printing.

| Core | Rows | Formal proven | `read_slang` co-simulated | pass | **diverge** | artefact / no oracle | `read_uhdm` co-simulated | pass | **diverge** | artefact | Undriven |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| **Ibex** | 28 | 22 | 24 | 21 | 0 | 3 | 25 | 21 | 0 | 4 | 0 |
| **rp32 (R5P)** | 13 | 5 | 5 | 2 | 0 | 3 | 6 | 2 | 0 | 4 | 0 |
| **fx68k** | 22 | 19 | 11 | 7 | 0 | 4 | 12 | 8 | 0 | 4 | 0 |
| **Syntacore SCR1** | 37 | 29 | 36 | 36 | 0 | 0 | 36 | 36 | 0 | 0 | 0 |
| **RgGen** | 25 | 25 | 23 | 23 | 0 | 0 | 23 | 23 | 0 | 0 | 0 |
| **VeeR EH1** | 67 | 55 | 62 | 62 | 0 | 0 | 62 | 62 | 0 | 0 | 0 |
| **TNoC** | 43 | 20 | 9 | 9 | 0 | 0 | 9 | 9 | 0 | 0 | 0 |
| **WireGuard FPGA** | 36 | 25 | 28 | 28 | 0 | 0 | 29 | 28 | 0 | 1 | 0 |
| **VeeR EL2** | 91 | 77 | 82 | 82 | 0 | 0 | 83 | 83 | 0 | 0 | 0 |
| **VeeR EH2** | 100 | 81 | 91 | 90 | **1** | 0 | 91 | 91 | 0 | 0 | 0 |
| **RSD** | 165 | 118 | 139 | 135 | **3** | 1 | 142 | 140 | **1** | 1 | 0 |
| **BlackParrot** | 124 | 59 | 68 | 64 | **3** | 1 | 78 | 77 | 0 | 1 | 0 |
| **OpenTitan** (upstream) | 32 | 28 | 29 | 26 | 0 | 3 | 29 | 26 | 0 | 3 | 0 |
| **OpenTitan IP library** (upstream, the other 44 blocks) | 605 | 536 | 535 | 529 | **1** | 5 | 537 | 530 | **1** | 6 | 0 |
| **OpenTitan Earlgrey** (the `top_earlgrey` chip top) | 1 | 0 | 1 | 1 | 0 | 0 | 1 | 1 | 0 | 0 | 0 |
| **Pavona** (300 modules + 100 chip instances) | 400 | 380 | 390 | 380 | 0 | 10 | 389 | 379 | 0 | 10 | 0 |
| **Ariane CVA6** (142 modules + 138 core instantiations, the latter formal-only) | 280 | 227 | 135 | 128 | **1** | 6 | 133 | 127 | 0 | 6 | 0 |
| **Ariane CVA6 flavours** (the three other sv-tests configurations: HPDcache, H-extension, RV32) | 429 | 307 | 405 | 382 | **5** | 18 | 398 | 380 | 0 | 18 | 0 |
| **Caliptra** | 22 | 19 | 18 | 18 | 0 | 0 | 18 | 18 | 0 | 0 | 0 |
| **XiangShan** (香山) | 21 | 18 | 21 | 21 | 0 | 0 | 21 | 21 | 0 | 0 | 0 |
| **XiangShan core** (香山) | 2002 | 1604 | 1876 | 1870 | **6** | 0 | 1877 | 1877 | 0 | 0 | 0 |
| **External IP** (the other 40 repos; the XiangShan library is the row above) | 6819 | 5557 | 5830 | 5726 | **36** | 68 | 5898 | 5778 | **17** | 103 | 0 |
| **chipsalliance/sv-tests** | 708 | 17 | 10 | 10 | 0 | 0 | 10 | 10 | 0 | 0 | 0 |
| **sv-synth-tests** (the converted sv-tests of `test/sv_tests`) | 434 | 420 | 405 | 401 | 0 | 4 | 411 | 406 | 0 | 5 | 0 |
| **sv-yosys-issues** (the YosysHQ/yosys SystemVerilog-issue corpus of `test/yosys_issues`) | 212 | 151 | 154 | 145 | 0 | 9 | 177 | 162 | **1** | 14 | 0 |
| **sv-elab-issues** (the povik/sv-elab issue corpus of `test/sv_elab_issues`) | 138 | 60 | 49 | 46 | **1** | 2 | 61 | 57 | **1** | 3 | 0 |
| **slang-issues** (the MikePopoloski/slang synthesizable issue corpus of `test/slang_issues`) | 178 | 67 | 57 | 51 | **2** | 4 | 64 | 54 | **2** | 8 | 0 |
| **All sweeps** (25 workflows) | **13032** | **9926** | **10493** | **10293** | **59** | **141** | **10620** | **10406** | **23** | **191** | **0** |

**23 `read_uhdm` divergences** across 10620 co-simulated rows: 10406 pass
outright and 191 are divergences a SAT miter proved to be simulation
artefacts.  The 23, with what has happened to each since the run (**9 resolved by
[#2086](https://github.com/chipsalliance/uhdm2rtlil/pull/2086)**: 4 fixed, 5 adjudicated; they drop out
at the next run of their sweep):

| family | rows | status |
|---|---|---|
| Cheshire, CORE-V MCU, PULPissimo | 8 | rows `read_slang` cannot read, so there is no reference to adjudicate against: simulation models and interface shims (`SimDTM`, `tcdm_model`, `obi_sim_mem`, `cam_vip`, `rand_stream_mst`, `apbt1_interface`, `tcdm_interface`) and `axi_rt_unit_top_xilinx` -- OPEN, no reference |
| verilog-pcie | 3 | `pcie_us_if` (160 cycles), `pcie_us_if_cc` (71), `pcie_us_if_rq` (135), `read_slang` clean -- a regression since 2026-12-06 ([#2085](https://github.com/chipsalliance/uhdm2rtlil/issues/2085): two static selects of one variable in a `for` body, #1755) -- **FIXED by #2086**, all three co-sim PASS and formally equivalent |
| aib-phy-hardware | 2 | `aib_channel_n` (37 cycles) and `aibio_ana_top` (278), whose co-sim builds for the first time in this run (before: `skip (sim build)`); `read_slang` cannot read them -- **ADJUDICATED by #2086**: behavioural analog models whose clock phases come from run-time real-valued delays, which no synthesized netlist reproduces |
| OpenPiton | 4 | `oled_transform`, 67 cycles, `read_slang` clean -- **ADJUDICATED by #2086**: an out-of-range read of its 128-entry table (index 212), X by the LRM, which Verilator and `read_slang` wrap (the formal side was adjudicated on 2026-11-08); the clock-header cells `bw_clk_cl_fpu_cmp`, `bw_clk_cl_sparc_cmp` and `cluster_header`, 1 to 3 cycles, which `read_slang` cannot read -- OPEN, no reference |
| RSD | 1 | `DCacheArray`, 98 cycles, `read_slang` clean -- a regression since 2026-12-03 (#1753: a dead loop variable `way` dropped the binding of an inlined function's formal of the same name) -- **FIXED by #2086**, co-sim PASS |
| OpenTitan IP library | 1 | `rstmgr_crash_info`, 202 cycles; `read_slang` cannot elaborate it -- OPEN |
| sv-yosys-issues | 1 | issue #4574 (shareable memory ports), 161 cycles; `read_slang` cannot run it -- **ADJUDICATED by #2086**: `integer word_addr = AD*2;` is a variable initializer, once at time 0 by the LRM (Verilator); read_uhdm and read_verilog read it as continuous |
| sv-elab-issues | 1 | issue #249 (initializers ignored), 135 cycles; `read_slang` errors on it -- **ADJUDICATED by #2086**, the same variable-initializer reading as #4574 |
| slang-issues | 2 | #1124 (`initial begin a <= 1; b <= a; end`: the LRM leaves `b` X, read_uhdm and read_verilog give 1) and #331 (`initial c = a;` from an input, read as continuous); `read_slang` cannot read either -- OPEN |

`read_slang`, measured on the same rows under the same stimulus, diverges on
59 of its own (141 more rows are divergences both netlists share, the miter
adjudicated, or have no oracle).  The `read_slang` divergences are listed with
their reasons in [slang_unsupported.md](slang_unsupported.md).

### Provenance

The numbers are the **latest passing run of each of the 25 sweep workflows**,
2026-12-13 to 2026-12-14, 85 family reports in `build/sweeps/_night1214`,
counted by [`test/sweep_table.py`](../test/sweep_table.py): **13032 rows, 9926
formally proven, `read_uhdm` 10406 co-sim passes, `read_slang` 10293**, 0
undriven.  The VHDL sweep (`sweep-vhdl.yml`) is not a co-simulation sweep and
is not counted here; its ratchet is `test/VHDL/expected.txt`.

Run ids: black-parrot 49082760277, caliptra 49219520111, cva6 49061737857,
cva6-flavours 49214967867, earlgrey 49229786708, ext (External IP + OpenTitan
IP library + XiangShan library) 49208603388, fx68k 49239251207, ibex
49056466392, opentitan 49078755702, pavona 49208656062, rggen 49087069821, rp32
49201546846, rsd 49067956356, scr1 49200410961, slang-issues 49073274149,
sv-elab-issues 49218917788, sv-synth-tests 49212092612, sv-tests 49063449291,
sv-yosys-issues 49068190689, tnoc 49088450270, veer-eh1 49063107512, veer-eh2
49211590386, veer-el2 49072663129, wireguard-fpga 49089957662, xiangshan-core
49215497525.

### Formal-only `differs` rows that are adjudicated non-defects

- **CVA6's 5 `differs` rows are adjudicated non-defects**, each re-checked on
  2026-10-19 against its own counterexample: `hpdcache_cmo` is a
  **unique-case violation** (the solver sets `is_flush_by_nline`,
  `is_flush_all` and `is_fence` at once, so two arms of
  `unique case (1'b1)` match and either lowering is licensed);
  `hpdcache_uncached` is **unprovable by construction** -- the differing bit
  is in `mem_req_atomic`, which that `always_comb` never assigns on the path
  taken, and BOTH netlists then hold it through the same combinational
  self-hold, which SAT reads as two independent free values;
  `csr_regfile` is an **init-state** difference, because we fold `dcsr`'s
  reset-only `xdebugver` field to a constant while `read_slang` keeps a flop
  and the miter's `-set-init-zero` pins both initial states to 0;
  `macro_decoder` and `zcmt_decoder` are **latch-vs-self-feedback** -- we
  infer a latch for a comb variable the source leaves unassigned on the
  illegal-instruction path (22 and 5 of them) where `read_slang` builds a
  combinational loop SAT treats as free.  Every undriven row is a net the
  source never assigns, which the sweeps tell apart from a dropped driver.
- **Still open on our side:** the sweep rows where `read_slang` tracks the RTL and
  we do not are listed, in the same format as slang's own failures, in the "other
  direction" section of [docs/slang_unsupported.md](docs/slang_unsupported.md).
- CVA6 is the one family excluded from the local `--no-cva6` developer run, so
  read the nightly rather than a local run for its figures.

## The reference frontend's own record

**How the reference frontend itself does.** The left-most column of every sweep
table co-simulates the `read_slang` netlist against the same RTL, so the sweeps
also measure the frontend they compare against.  Every row where it does not
track the RTL -- and every design it cannot read at all, in the sweeps, in the
local test suite and in the upstream Yosys tests -- is collected in ONE report,
[slang_unsupported.md](slang_unsupported.md): one format (reason, link
to the test, recipe to reproduce), the recipes described up front.  Rows the
harness could not give slang a fair run on (a module no file of the test defines,
a test invalid on purpose, a design no frontend elaborates, a co-sim both netlists
fail identically) are in [incomplete_testcases.md](incomplete_testcases.md)
with a statement of which frontends fail on them.  The same report lists the
**other direction** -- rows where `read_slang` is clean and OURS is wrong --
because a document that can only record another tool's mistakes is not a
measurement.

**What the reference frontend cannot read.** 146 sweep rows carry
`no reference (read_slang fails)` -- `read_slang` cannot elaborate the module,
so there is nothing for the miter or the co-sim to judge us against -- and of
the 125 rows where it does build a netlist that diverges from the RTL (the
*diverge* and *artefact / no oracle* columns of the table above), **34 are
rows ours passes outright**.
The other 91 are rows where both netlists diverge
and a miter has adjudicated ours as the same simulation artefact, which is the
shared-divergence class rather than a verdict on either frontend.  Every one of
these is in [slang_unsupported.md](slang_unsupported.md) with the
reason, a link to the module's source and the recipe that reproduces it, next
to the local and upstream tests slang cannot read.  Rows that carry no verdict
for either side -- a design neither frontend elaborates, a co-sim both netlists
fail identically, a testbench Verilator could not build -- sit in
[incomplete_testcases.md](incomplete_testcases.md) with a statement of
which frontends fail on them.  Most of what used to be counted as unreadable was the harness, not slang
(a configuration the design forbids at its defaults, a withheld package or
macro, an unwrapped interface port, an unroll limit, a header never vendored),
and is excluded rather than scored.

## The 4-frontend matrix: `uhdm`, `sv2v`, `slang`, `verilog`

The 4-frontend regression matrix (`make test-matrix`, run nightly) synthesizes
every test's SystemVerilog through **four** frontends and ranks them by how much
SV each handles **correctly**. Every netlist is verified either by **formal
equivalence** — Yosys `equiv_induct` plus a sound SAT-from-reset miter, against
the Yosys Verilog-frontend golden — **and/or** by **high-activity randomized
Verilator co-simulation** against the original RTL. A result counts as *Correct*
only when one of those checks proves it equivalent; *SV-only* means the frontend
synthesized SystemVerilog that the native Verilog frontend cannot even read (no
golden to compare against, so it is verified against the RTL by co-simulation).

The nightly run
([Frontend Matrix](https://github.com/chipsalliance/uhdm2rtlil/actions/workflows/frontend-matrix.yml),
2046 tests, run 44548705897 on 2026-11-19) reports two things separately: what each frontend could **read**,
and — where a `read_verilog` golden exists to compare against — whether it was
**right**.

| Frontend | Read | Failed to read | Correct | Incorrect | No golden | Unknown |
|---|---:|---:|---:|---:|---:|---:|
| **`uhdm`** (this project) | **2013** | 41 | 1131 | 24 | 768 | 82 |
| `sv2v` | 1798 | 249 | 1083 | 0 | 631 | 83 |
| `slang` (Yosys sv-elab) | 1737 | 309 | 932 | 0 | 664 | 141 |
| `verilog` (Yosys native, the golden) | 1194 | 852 | 1194 | 0 | — | 0 |

*Failed to read* = failed + crashed + timed out + out-of-memory.  *No golden* = this
frontend synthesized but `read_verilog` could not, so there is nothing to
compare against — a capability win, verified against the RTL by co-simulation
rather than formally.  *Unknown* = formal non-equivalence the co-sim could not
adjudicate.  No test is a *disagreement* (one frontend incorrect where
another is correct).  `uhdm`'s 41 failures to read are 33 failures and 8
timeouts over the matrix's 6-minute limit (`macc` and three Yosys `arch`
multiplier tests, `genscope_memory_dyn_index`, and the rp32 SoC / CSR tops).

On this corpus the UHDM frontend reads the most SystemVerilog — **2013 of 2046**,
including **768 designs the native Verilog frontend cannot read at all**.

**How to read this table honestly:**

- **It is a self-run benchmark on a largely self-authored corpus.** The matrix is
  mostly this project's own test suite (plus imported Yosys and
  chipsalliance/UHDM-integration tests), and many tests were added specifically to
  exercise constructs this frontend targets. The ranking is real but it is *not* a
  neutral third-party comparison — a tool graded on the set its authors curated is
  playing at home. Read "#1 by ~10 points" in that light.
- **The benchmark rewards breadth over conservatism.** `sv2v` and `slang` report
  **0 incorrect** results here; `uhdm`'s **24** are a real (tracked) triage backlog
  in `test/failing_tests.txt`. Ranking by how much is read favors breadth, but
  "accepts less yet is never wrong on what it accepts" is a legitimate — sometimes
  preferable — posture, and it's the one `sv2v`/`slang` show on this corpus. Their
  higher "Failed to read" counts (249 / 309 vs 41) reflect that trade-off, not a
  defect.
- **Coverage ≠ ecosystem fit.** `slang`/sv-elab is the frontend that has been
  **upstreamed into Yosys itself**, ships in the OSS CAD Suite, and is used by
  OpenROAD — adoption, integration, and maintenance advantages a nightly coverage
  count does not capture. If your criterion is *maximum SV coverage through the
  Surelog/UHDM path today*, this table favors `uhdm`; if it is *what is maintained
  and integrated for production*, sv-elab has the stronger case. Both can be true.

`verilog` is the golden reference, so it has no *SV-only* column and its ceiling is
the SV subset it can parse. Numbers are from one nightly run and drift between runs
(seq-equiv induction is inductively incomplete on some designs) — treat any single
figure as approximate.

The 24 `uhdm` *Incorrect* tests are what remains of the 349 DUTs imported from
[chipsalliance/UHDM-integration-tests](https://github.com/chipsalliance/UHDM-integration-tests)
(`test/<Name>/dut.sv`); they are tracked in `test/failing_tests.txt`.

## Related reports

- Everything `read_slang` cannot read or gets wrong -- across the sweeps, the
  internal tests and the generated upstream Yosys tests, with reproduce recipes
  -- and the rows where it is right and `read_uhdm` is wrong →
  [slang_unsupported.md](slang_unsupported.md)
- Tests no frontend can be judged on → [incomplete_testcases.md](incomplete_testcases.md)
- chipsalliance/sv-tests, the LRM-chapter corpus, per test → [sv_tests_coverage.md](sv_tests_coverage.md)
- Pavona per-IP table → [pavona_sweep.md](pavona_sweep.md); external-IP families → [ext_ip.md](ext_ip.md)
- The frontend matrix harness → [`test/FRONTEND_MATRIX_README.md`](../test/FRONTEND_MATRIX_README.md)
