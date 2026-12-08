# checkrtl on the top cores: recorded results

Written by `test/checkrtl_regression.py --update`; do not edit. The same data, with the details of each failure, is in `results.json`.

`checkrtl -rule all -mt max`, 32 threads, 121 GB, runs of 2026-12-07. Times in seconds of wall clock (Surelog for the elaboration; `read_uhdm`, `hierarchy` and `checkrtl` for the check), memory as the peak resident size in MB.

| core | design | top | status | flip-flop bits | DFT score | violations | waived | elab s | elab MB | check s | check MB |
|---|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| ibex | Ibex, ibex_top | `ibex_top` | ok | 2,050 | 38 | 375 | 0 | 2 | 361 | 0 | 128 |
| ibex-tracing | Ibex, ibex_top_tracing | `ibex_top_tracing` | ok | 3,552 | 40 | 503 | 0 | 3 | 402 | 2 | 303 |
| rp32-degu | rp32, r5p_degu_soc_top | `r5p_degu_soc_top` | ok | 1,123 | 72 | 397 | 0 | 1 | 144 | 0 | 94 |
| rp32-mouse | rp32, r5p_mouse_soc_top | `r5p_mouse_soc_top` | ok | 960 | 70 | 277 | 0 | 1 | 89 | 0 | 65 |
| rp32-vfriendly | rp32, soc_vfriendly | `r5p_degu_soc_top` | ok | 1,123 | 72 | 397 | 0 | 1 | 144 | 0 | 94 |
| cva6 | CVA6, cv64a6_imafdc_sv39 | `cva6` | ok | 176,483 | 90 | 1,659 | 0 | 8 | 1,239 | 53 | 3,507 |
| cva6-hpdcache | CVA6, cv64a6_imafdc_sv39_hpdcache | `cva6` | ok | 88,346 | 89 | 1,933 | 0 | 8 | 1,238 | 54 | 3,307 |
| cva6-hext | CVA6, cv64a6_imafdch_sv39 | `cva6` | ok | 178,274 | 90 | 1,521 | 0 | 8 | 1,238 | 54 | 3,538 |
| cva6-rv32 | CVA6, cv32a6_imac_sv32 | `cva6` | ok | 44,457 | 89 | 1,453 | 0 | 8 | 1,521 | 40 | 2,832 |
| earlgrey-surelog | OpenTitan Earlgrey (Surelog submodule copy), with its SDC and waivers | `top_earlgrey` | ok | 77,900 | 42 | 6,011 | 1,149 | 14 | 1,719 | 109 | 3,717 |
| black-parrot-unicore | BlackParrot (Surelog submodule copy), bp_unicore | `bp_unicore` | ok | 15,232 | 83 | 1,843 | 0 | 47 | 7,653 | 66 | 6,084 |
| caliptra | Caliptra, caliptra_top | `caliptra_top` | ok | 204,838 | 36 | 6,089 | 0 | 24 | 3,283 | 424 | 17,376 |
| pavona-egret | Pavona, top_egret | `top_egret` | ok | 149,451 | 42 | 13,582 | 0 | 64 | 5,303 | 424 | 10,142 |
| pavona-dragonfly | Pavona, top_dragonfly | `top_dragonfly` | ok | 176,385 | 42 | 11,667 | 0 | 82 | 6,331 | 593 | 11,459 |
| earlgrey | OpenTitan Earlgrey (lowRISC/opentitan) | `top_earlgrey` | ok | 154,181 | 42 | 14,020 | 0 | 80 | 5,516 | 748 | 11,334 |
| opentitan-otbn | OpenTitan IP, otbn | `otbn` | ok | 21,903 | 92 | 766 | 0 | 9 | 950 | 9 | 1,215 |
| opentitan-rv-core-ibex | OpenTitan IP, rv_core_ibex | `rv_core_ibex` | ok | 13,053 | 50 | 1,070 | 0 | 8 | 902 | 6 | 549 |
| caliptra-ss | Caliptra Subsystem, caliptra_ss_top_w_stub | `caliptra_ss_top_w_stub` | ok | 350,852 | 43 | 15,660 | 0 | 66 | 5,844 | 990 | 27,987 |
| adams-bridge | Adams Bridge, abr_top | `abr_top` | ok | 40,700 | 87 | 846 | 0 | 5 | 530 | 207 | 6,313 |
| black-parrot | BlackParrot, bp_processor | `bp_processor` | ok | 32,920 | 73 | 3,403 | 0 | 72 | 11,100 | 212 | 8,613 |
| scr1 | Syntacore SCR1, scr1_top_ahb | `scr1_top_ahb` | ok | 2,887 | 43 | 593 | 0 | 1 | 216 | 0 | 90 |
| veer-eh1 | VeeR EH1, veer_wrapper | `veer_wrapper` | ok | 15,512 | 42 | 1,020 | 0 | 5 | 525 | 4 | 368 |
| veer-eh2 | VeeR EH2, eh2_veer_wrapper | `eh2_veer_wrapper` | ok | 33,720 | 41 | 1,689 | 0 | 11 | 1,123 | 17 | 1,028 |
| veer-el2 | VeeR EL2, el2_veer_wrapper | `el2_veer_wrapper` | ok | 22,892 | 42 | 1,228 | 0 | 8 | 1,322 | 11 | 2,732 |
| veerwolf | VeeRwolf, veerwolf_core | `veerwolf_core` | ok | 26,134 | 91 | 1,670 | 0 | 8 | 873 | 7 | 1,016 |
| rsd | RSD, Main | `Main` | check failed | - | - | - | - | 60 | 10,478 | 170 | 9,233 |
| cve2 | CVE2, cve2_top_tracing | `cve2_top_tracing` | ok | 2,480 | 41 | 289 | 0 | 2 | 208 | 2 | 211 |
| cv32e40p | CV32E40P, cv32e40p_top | `cv32e40p_top` | ok | 2,613 | 34 | 425 | 0 | 3 | 391 | 1 | 139 |
| cv32e40x | CV32E40X, cv32e40x_core | `cv32e40x_core` | ok | 3,069 | 38 | 580 | 0 | 2 | 242 | 1 | 171 |
| cv32e40s | CV32E40S, cv32e40s_core | `cv32e40s_core` | ok | 3,495 | 43 | 763 | 0 | 3 | 293 | 2 | 241 |
| cv32e41p | CV32E41P, cv32e41p_core | `cv32e41p_core` | ok | 2,619 | 35 | 413 | 0 | 2 | 218 | 1 | 139 |
| core-v-mcu | CORE-V MCU, udma_subsystem | `udma_subsystem` | ok | 9,690 | 39 | 1,697 | 0 | 2 | 227 | 1 | 141 |
| cvw | CORE-V Wally, wallypipelinedsoc | `wallypipelinedsoc_cfg` | ok | 19,782 | 85 | 1,781 | 0 | 8 | 536 | 5 | 590 |
| cvfpu | CVFPU, fpnew_top | `fpnew_top` | ok | 4,086 | 68 | 835 | 0 | 4 | 397 | 6 | 805 |
| openc910 | OpenC910, rv_integration_platform | `rv_integration_platform` | ok | 262,631 | 35 | 13,712 | 0 | 36 | 5,003 | 40 | 3,100 |
| opene906 | OpenE906, soc | `soc` | ok | 15,887 | 79 | 2,839 | 0 | 6 | 1,229 | 4 | 534 |
| boom | BOOM, ExampleRocketSystem | `ExampleRocketSystem` | ok | 376,658 | 86 | 118,608 | 0 | 174 | 11,878 | 152 | 3,525 |
| rocket-chip | Rocket Chip, ExampleRocketSystem | `ExampleRocketSystem` | ok | 59,410 | 74 | 30,216 | 0 | 24 | 2,759 | 19 | 893 |
| gemmini | Gemmini, ExampleRocketSystem | `ExampleRocketSystem` | ok | 412,510 | 66 | 61,505 | 0 | 41 | 5,547 | 37 | 2,643 |
| xiangshan | XiangShan core (checked-in RTL), XSTop | `XSTop` | ok | 981,883 | 75 | 114,764 | 0 | 184 | 23,426 | 142 | 8,080 |
| xiangshan-gen | XiangShan core (generated), XSTop | `XSTop` | ok | 1,484,305 | 74 | 190,431 | 0 | 334 | 35,809 | 598 | 11,953 |
| xiangshan-lib | XS-Verilog-Library, fpdiv_scalar_r64 | `fpdiv_scalar_r64` | ok | 338 | 77 | 202 | 0 | 1 | 87 | 0 | 64 |
| openpiton | OpenPiton, chip | `chip` | ok | 671,036 | 36 | 45,087 | 0 | 35 | 4,173 | 38 | 3,107 |
| biriscv | biRISC-V, riscv_top | `riscv_top` | ok | 8,431 | 78 | 352 | 0 | 1 | 169 | 1 | 162 |
| zipcpu | ZipCPU, zipsystem | `zipsystem` | ok | 3,495 | 81 | 294 | 0 | 2 | 313 | 0 | 79 |
| hazard3 | Hazard3, hazard3_cpu_1port | `hazard3_cpu_1port` | ok | 868 | 79 | 324 | 0 | 1 | 195 | 0 | 138 |
| serv | SERV, servant | `servant` | ok | 287 | 92 | 276 | 0 | 1 | 92 | 0 | 51 |
| vexriscv | VexRiscv, VexRiscv | `VexRiscv` | ok | 2,916 | 75 | 596 | 0 | 1 | 136 | 0 | 70 |
| naxriscv | NaxRiscv, NaxRiscv | `NaxRiscv` | ok | 10,324 | 52 | 3,070 | 0 | 5 | 717 | 6 | 228 |
| litex | LiteX, sim | `sim` | ok | 2,676 | 74 | 732 | 0 | 1 | 134 | 0 | 71 |
| fx68k | fx68k, fx68k | `fx68k` | ok | 1,004 | 65 | 454 | 0 | 1 | 168 | 1 | 122 |
| pulpissimo | PULPissimo, fc_subsystem | `fc_subsystem` | ok | 8,223 | 68 | 1,341 | 0 | 7 | 832 | 4 | 468 |
| cheshire | Cheshire, cheshire_soc | `cheshire_soc_bound` | check failed | - | - | - | - | 18 | 2,421 | 13 | 2,175 |
| snitch | Snitch, snitch_cc | `snitch_cc` | ok | 2,889 | 88 | 519 | 0 | 12 | 1,425 | 12 | 491 |
| sonata-system | Sonata system, hyperram | `hyperram` | ok | 1,519 | 85 | 290 | 0 | 2 | 239 | 0 | 78 |
| nvdla | NVDLA, NV_NVDLA_partition_p | `NV_NVDLA_partition_p` | ok | 171,896 | 36 | 35,413 | 0 | 40 | 4,624 | 107 | 1,998 |
| vta | VTA, Core | `Core` | ok | 10,725 | 94 | 1,047 | 0 | 2 | 334 | 0 | 141 |
| tnoc | TNoC, tnoc_fabric | `tnoc_fabric` | check failed | - | - | - | - | 13 | 2,388 | 24 | 8,161 |
| rggen | RgGen, block_0 | `block_0` | ok | 913 | 96 | 1,234 | 0 | 1 | 162 | 2 | 243 |
| aib-phy | AIB PHY, aib_phy_top | `aib_phy_top` | ok | 449,220 | 38 | 27,737 | 0 | 36 | 5,004 | 39 | 5,626 |
| aib-protocols | AIB protocols, lpif | `lpif` | ok | 2,090 | 96 | 284 | 0 | 2 | 573 | 0 | 92 |
| axi | PULP AXI, axi_xp | `axi_xp_bound` | ok | 142 | 99 | 42 | 0 | 2 | 207 | 0 | 63 |
| apb | PULP APB, apb_cdc | `apb_cdc_bound` | ok | 484 | 94 | 54 | 0 | 1 | 72 | 0 | 49 |
| common-cells | PULP common_cells, cc_cdc_fifo_gray_clearable | `cc_cdc_fifo_gray_clearable` | ok | 88 | 93 | 66 | 0 | 0 | 63 | 0 | 49 |
| register-interface | PULP register_interface, axi_to_reg_v2 | `axi_to_reg_v2` | ok | 185 | 79 | 201 | 0 | 1 | 123 | 0 | 69 |
| verilog-ethernet | verilog-ethernet, udp_complete_64 | `udp_complete_64` | ok | 5,536 | 89 | 200 | 0 | 1 | 130 | 1 | 115 |
| verilog-pcie | verilog-pcie, pcie_us_if | `pcie_us_if` | ok | 10,490 | 76 | 234 | 0 | 1 | 106 | 0 | 87 |
| hdmi | hdl-util hdmi, hdmi | `hdmi` | ok | 551 | 97 | 117 | 0 | 0 | 64 | 0 | 97 |
| **65 of 68 checked** |  |  |  | 6,842,372 |  | 748,696 | 1,149 | 1,614 | 35,809 | 5,463 | 27,987 |

Not checked:

- rsd: check failed: ERROR: Module `Main' not found!
- cheshire: check failed: ERROR: Output port $paramod\cheshire_soc\Cfg=s32'00000000000000000000000000000000\ExtHartinfo=s32'00000000000000000000000000000000$typaram_1_1_1_2_1_220_86_220_86_220_86_220_86_1_1_1_1_1_1_1_1_1_1_1_1
- tnoc: check failed: ERROR: Could not find wire 'flit_if' for bit select

## Violations per rule

| core | xctrl | unused | dftscan | testability | cdc | depth | reconv | rststyle | dftx | dead | stuck | xsource | rstsync | cdcbus | rdc | dftclk | dftlatch | latch | undriven | dftscore | oneclock | clkdata | portwidth | looppath | dftrst | rstenable | rstclk | multidriven | combloop | fsm | clkedge | cdcdup | dftpulse | clkgate | initonly | casepragma | rstglitch |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| ibex | 83 | 25 | 100 | 127 |  | 21 |  |  | 4 |  |  |  |  |  |  | 1 |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| ibex-tracing | 85 | 53 | 159 | 132 |  | 22 |  |  | 8 |  | 5 | 20 |  |  |  | 1 |  |  | 1 | 6 |  |  |  |  |  |  |  |  | 1 |  |  |  |  |  | 1 |  |  |
| rp32-degu | 3 | 198 |  | 99 |  | 8 |  | 1 | 46 |  | 7 | 26 |  |  |  |  |  |  | 1 | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| rp32-mouse | 1 | 135 |  | 76 |  |  |  | 1 | 22 |  | 7 | 26 |  |  |  |  |  |  | 2 | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| rp32-vfriendly | 3 | 198 |  | 99 |  | 8 |  | 1 | 46 |  | 7 | 26 |  |  |  |  |  |  | 1 | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| cva6 | 69 | 742 |  | 640 |  | 71 |  | 40 | 18 | 2 | 11 | 30 |  |  |  |  | 4 |  | 21 | 6 |  |  |  |  |  | 2 |  |  |  | 1 |  |  |  |  |  |  |  |
| cva6-hpdcache | 69 | 792 |  | 843 |  | 85 |  | 24 | 27 | 5 | 11 | 31 |  |  |  |  | 3 |  | 28 | 6 |  |  | 2 |  |  | 4 |  |  |  | 1 |  |  |  |  |  |  |  |
| cva6-hext | 69 | 624 |  | 634 |  | 71 |  | 40 | 18 | 2 | 5 | 30 |  |  |  |  | 4 |  | 14 | 6 |  |  |  |  |  | 1 |  |  |  | 1 |  |  |  |  |  |  |  |
| cva6-rv32 |  | 680 |  | 612 |  | 66 |  | 16 | 11 | 3 | 9 | 1 |  |  |  |  | 3 |  | 38 | 6 |  |  | 2 |  |  | 5 |  |  |  | 1 |  |  |  |  |  |  |  |
| earlgrey-surelog | 672 | 382 | 1,583 | 2,415 | 260 | 191 | 52 | 165 | 45 | 45 | 2 | 2 | 4 | 75 | 38 | 18 |  |  |  | 6 | 12 |  | 5 |  | 2 |  |  |  |  | 2 |  |  | 2 | 2 |  |  |  |
| black-parrot-unicore | 109 | 597 |  | 1,057 |  | 29 |  |  | 17 | 4 |  | 15 |  |  |  |  |  |  | 3 | 6 |  |  | 3 |  |  | 1 |  |  |  |  | 1 |  |  |  |  |  |  |
| caliptra |  | 1,599 | 1,596 | 1,978 | 36 | 337 | 23 | 282 | 7 | 80 | 26 |  |  |  | 87 | 22 |  | 1 |  | 6 |  |  | 10 |  | 3 |  |  |  |  |  | 1 |  |  |  |  |  |  |
| pavona-egret | 14 | 1,087 | 3,281 | 4,817 | 1,647 | 920 | 807 | 312 | 81 | 90 |  | 1 | 7 | 274 | 133 | 18 |  |  | 1 | 6 | 9 | 1 | 6 |  | 7 | 5 |  | 1 |  | 5 |  |  | 1 |  |  |  |  |
| pavona-dragonfly | 15 | 1,039 | 2,667 | 4,512 | 1,019 | 1,065 | 586 | 206 | 61 | 64 |  | 1 | 4 | 245 | 92 | 9 |  |  | 1 | 6 | 4 |  | 6 |  | 6 | 3 |  | 1 |  | 6 |  |  | 1 |  |  |  |  |
| earlgrey | 23 | 1,026 | 3,405 | 4,929 | 1,711 | 929 | 1,082 | 296 | 58 | 93 |  | 3 | 7 | 207 | 129 | 18 |  |  |  | 6 | 11 | 1 | 10 |  | 7 | 5 |  | 1 |  | 5 |  |  | 1 |  |  |  |  |
| opentitan-otbn | 23 | 119 |  | 521 |  | 63 |  | 10 | 4 | 4 |  |  |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| opentitan-rv-core-ibex |  | 102 | 394 | 440 | 1 | 86 |  | 10 | 9 | 2 |  | 2 |  |  | 12 | 1 |  |  | 2 | 6 |  |  |  |  | 1 |  |  |  |  |  |  |  |  |  |  |  |  |
| caliptra-ss |  | 3,942 | 2,925 | 4,062 | 2,383 | 747 | 63 | 425 | 46 | 635 | 30 |  | 7 | 106 | 62 | 53 |  | 2 | 73 | 6 | 1 |  | 32 |  | 7 |  |  |  | 1 | 1 | 2 | 9 |  |  |  |  |  |
| adams-bridge |  | 242 |  | 458 |  | 7 |  | 112 | 2 | 2 | 16 |  |  |  |  |  |  |  |  | 6 |  |  | 1 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| black-parrot | 221 | 1,555 | 3 | 1,444 |  | 118 |  |  | 26 | 5 | 1 | 15 |  |  |  | 1 | 2 |  | 3 | 6 |  |  | 2 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| scr1 | 179 | 25 | 158 | 171 | 2 | 18 |  | 7 | 4 |  |  | 4 | 1 |  |  | 1 |  |  |  | 6 | 1 |  |  |  | 2 |  |  |  |  |  | 2 |  |  |  |  |  |  |
| veer-eh1 |  | 458 | 43 | 340 | 11 | 80 | 7 | 2 | 3 | 33 |  | 3 |  |  | 4 |  |  |  | 27 | 6 |  |  |  |  | 2 |  |  |  |  |  | 1 |  |  |  |  |  |  |
| veer-eh2 |  | 873 | 52 | 439 | 12 | 164 | 8 | 2 | 4 | 50 |  | 4 |  |  | 4 |  |  |  | 64 | 6 |  |  | 4 |  | 2 |  |  |  |  |  | 1 |  |  |  |  |  |  |
| veer-el2 |  | 496 | 48 | 402 | 10 | 174 | 7 | 2 |  | 40 |  |  |  |  | 4 |  |  |  | 36 | 6 |  |  |  |  | 2 |  |  |  |  |  | 1 |  |  |  |  |  |  |
| veerwolf | 13 | 762 |  | 581 |  | 174 |  | 24 | 4 | 47 | 1 | 3 |  |  |  |  |  |  | 49 | 6 |  |  |  |  |  |  |  |  |  | 1 |  |  |  |  |  |  |  |
| cve2 |  | 49 | 65 | 135 |  | 19 |  |  | 2 |  |  |  |  |  |  | 1 | 1 | 1 | 7 | 6 |  |  | 1 |  |  |  |  |  | 1 |  |  |  |  |  | 1 |  |  |
| cv32e40p |  | 144 | 136 | 127 |  | 4 |  | 2 |  |  | 2 |  |  |  |  | 1 |  |  | 3 | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| cv32e40x |  | 210 | 134 | 205 |  | 20 |  | 8 |  |  | 1 | 5 |  |  |  | 1 |  |  |  | 6 |  |  | 8 |  |  |  |  | 1 |  |  |  |  |  |  |  |  |  |
| cv32e40s |  | 307 | 139 | 278 |  | 26 |  | 8 |  |  | 2 | 1 |  |  |  | 2 |  |  |  | 6 |  |  | 4 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| cv32e41p |  | 135 | 136 | 123 |  | 4 |  | 2 | 1 |  | 4 |  |  |  |  | 1 |  |  | 1 | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| core-v-mcu |  | 146 | 629 | 368 | 267 |  | 52 | 42 | 2 | 2 | 6 |  | 3 | 142 |  | 11 |  |  | 15 | 6 | 1 |  |  |  |  |  |  |  |  | 2 | 3 |  |  |  |  |  |  |
| cvw | 30 | 443 |  | 1,105 |  | 128 |  | 2 | 6 | 3 | 6 | 26 |  |  |  |  |  |  | 5 | 6 |  |  | 3 |  |  | 4 |  |  |  |  | 1 |  |  |  |  |  |  |
| cvfpu |  | 363 |  | 405 |  | 1 |  | 8 | 14 | 2 |  | 30 |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| openc910 | 97 | 1,504 | 8,427 | 2,233 | 35 | 18 | 1 | 412 | 237 | 21 | 25 | 439 |  |  | 213 | 6 |  | 1 |  | 6 | 2 |  |  |  | 13 | 9 |  | 2 |  | 2 | 2 | 2 |  |  |  |  |  |
| opene906 | 178 | 750 | 131 | 1,108 | 17 | 60 | 57 | 164 | 247 | 2 | 7 | 55 | 1 | 19 |  | 2 | 3 | 4 | 2 | 6 |  |  |  |  | 2 | 2 |  |  |  | 3 | 2 |  |  |  |  |  |  |
| boom | 22,534 | 85,143 | 3 | 2,002 | 1,881 | 189 | 167 |  | 70 | 28 | 194 | 21 | 1 |  |  |  |  |  | 2 | 6 |  |  |  |  | 1 |  |  |  |  |  |  |  |  |  |  |  |  |
| rocket-chip | 4,677 | 21,784 | 3 | 1,054 | 1,225 | 16 | 155 |  | 14 | 19 | 61 | 4 | 1 |  |  |  |  |  | 2 | 6 |  |  |  |  | 1 |  |  |  |  |  |  |  |  |  |  |  |  |
| gemmini | 14,627 | 36,239 | 3 | 1,870 | 4,582 | 53 | 155 |  | 36 | 20 | 192 | 6 | 1 |  |  |  |  |  | 2 | 6 |  |  | 1 |  | 1 |  |  |  |  |  |  |  |  |  |  |  |  |
| xiangshan | 53,588 | 19,720 | 23,079 | 7,815 | 4 | 245 |  | 36 | 246 | 72 | 330 |  |  | 3 | 18 | 31 |  |  |  | 6 | 1 |  |  |  | 1 |  |  |  |  |  |  |  |  |  |  |  |  |
| xiangshan-gen | 106,701 | 21,200 | 39,832 | 8,415 | 4 | 298 |  | 40 | 319 | 72 | 423 |  |  | 3 | 18 | 48 |  |  |  | 6 | 1 |  |  |  | 1 | 1 |  |  |  |  |  |  |  |  |  |  |  |
| xiangshan-lib | 93 | 59 |  | 32 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| openpiton | 2,829 | 863 | 39,366 | 497 | 65 | 1,152 | 33 |  | 71 | 11 | 1 | 17 | 2 |  |  | 64 | 2 | 3 | 33 | 6 | 3 |  |  |  | 2 | 2 |  |  |  | 2 |  |  |  |  |  |  |  |
| biriscv |  | 161 |  | 160 |  | 9 |  | 9 | 7 |  |  |  |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| zipcpu | 66 | 29 |  | 155 |  |  |  | 3 | 5 |  | 10 |  |  |  |  |  |  |  |  | 6 |  |  |  |  |  | 13 |  |  |  |  |  |  |  |  |  |  |  |
| hazard3 |  | 86 |  | 71 | 130 | 3 |  |  | 4 |  | 21 | 1 | 1 |  |  |  |  |  |  | 6 | 1 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| serv | 119 | 30 |  | 102 |  |  |  |  | 3 |  |  | 1 |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| vexriscv | 320 | 127 |  | 18 |  |  |  |  | 26 |  | 3 | 15 |  |  | 64 |  |  |  |  | 4 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| naxriscv | 2,119 | 455 |  | 90 |  |  |  |  | 180 |  | 18 | 97 |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  | 1 |  |  |  |  |  |  |  |
| litex | 429 | 184 |  | 24 |  |  |  |  | 26 |  | 4 | 16 |  |  |  |  |  |  | 2 | 5 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| fx68k | 256 | 32 |  | 95 |  |  |  |  | 21 |  |  | 20 |  |  |  |  |  |  |  | 6 |  |  |  |  |  | 20 |  |  |  |  |  |  |  |  |  |  |  |
| pulpissimo | 46 | 496 | 149 | 472 |  | 26 |  | 50 | 6 | 1 | 4 | 2 |  |  |  | 1 | 65 |  | 19 | 6 |  |  | 3 |  |  | 2 |  | 1 |  |  |  |  |  |  |  |  |  |
| snitch |  | 204 |  | 178 | 49 |  |  | 28 | 6 |  | 1 | 2 | 1 |  |  |  |  |  | 9 | 6 |  |  | 21 |  |  |  |  | 9 | 4 |  |  |  |  |  |  | 1 |  |
| sonata-system | 19 | 60 |  | 113 | 14 |  |  | 6 | 6 |  | 16 |  |  | 28 |  |  |  |  | 3 | 6 | 4 |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |
| nvdla | 15,375 | 2,706 | 13,459 | 1,745 |  | 3 |  | 38 | 410 | 54 |  | 419 |  |  |  | 103 | 480 | 489 | 1 | 6 |  |  | 5 |  | 2 |  | 1 | 14 | 4 |  |  |  |  |  |  |  | 1 |
| vta | 439 | 214 |  | 255 |  |  |  |  | 3 |  |  |  |  |  |  |  |  |  |  | 6 |  |  |  |  |  | 12 |  |  |  |  |  |  |  |  |  |  |  |
| rggen |  | 593 |  | 556 |  |  |  | 16 |  |  |  |  |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| aib-phy | 4 | 417 | 9,451 | 441 | 13,374 | 24 | 1,440 | 17 | 4 | 40 | 6 | 5 | 1,276 | 96 |  | 423 | 1 | 10 | 8 | 6 | 265 | 149 |  | 126 | 55 | 1 | 60 | 6 | 26 |  | 3 |  |  |  |  |  |  |
| aib-protocols |  | 210 |  | 57 |  |  |  | 9 |  | 2 |  |  |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| axi |  | 16 |  | 18 |  |  |  |  |  |  |  |  |  |  |  |  |  |  | 2 | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| apb |  | 1 |  | 42 |  |  |  | 4 |  |  |  |  |  |  |  |  |  |  |  | 6 | 1 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| common-cells |  | 1 |  | 51 |  |  | 2 | 6 |  |  |  |  |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| register-interface |  | 82 |  | 65 |  | 1 |  | 10 | 14 | 2 |  |  |  |  |  |  |  |  | 5 | 6 |  |  | 13 |  |  |  |  | 3 |  |  |  |  |  |  |  |  |  |
| verilog-ethernet |  | 72 |  | 101 |  |  |  |  | 13 | 1 | 3 |  |  |  |  |  |  |  |  | 6 |  |  | 2 |  |  |  |  |  |  | 2 |  |  |  |  |  |  |  |
| verilog-pcie |  | 116 |  | 60 |  |  |  |  | 45 |  |  |  |  |  |  |  | 3 | 3 |  | 6 |  |  | 1 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| hdmi |  | 26 |  | 61 | 4 | 2 |  |  | 3 |  | 5 | 3 |  |  |  |  |  |  | 3 | 6 | 2 |  | 2 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| **total** | 226,197 | 213,128 | 151,556 | 64,530 | 28,743 | 7,755 | 4,697 | 2,898 | 2,618 | 1,558 | 1,483 | 1,428 | 1,317 | 1,198 | 878 | 838 | 571 | 514 | 489 | 387 | 319 | 151 | 147 | 126 | 120 | 98 | 61 | 39 | 37 | 36 | 20 | 11 | 5 | 2 | 2 | 1 | 1 |

## The recorded violations

`expected/<core>.json`: 68 files, 10.3 MB, the first 1,000 violations of each rule. A run is compared with them, and any difference fails it.

## Nightly rotation

The cores whose peak is under 10,000 MB, over 7 nights (`--plan`):

- Monday (about 4 min): adams-bridge
- Tuesday (about 4 min): nvdla, cheshire, opentitan-rv-core-ibex, pulpissimo, cv32e40x, cv32e41p, axi, register-interface, xiangshan-lib
- Wednesday (about 4 min): earlgrey-surelog, cva6-rv32, snitch, cv32e40s, ibex-tracing, biriscv, vta, verilog-pcie, hdmi
- Thursday (about 4 min): black-parrot-unicore, cva6, veer-el2, opene906, ibex, aib-protocols, hazard3, rp32-vfriendly, serv
- Friday (about 4 min): gemmini, cva6-hext, tnoc, veerwolf, naxriscv, cve2, core-v-mcu, zipcpu, vexriscv, apb
- Saturday (about 4 min): openc910, cva6-hpdcache, rocket-chip, cvw, cvfpu, cv32e40p, sonata-system, scr1, rp32-degu, rp32-mouse
- Sunday (about 4 min): aib-phy, openpiton, veer-eh2, opentitan-otbn, veer-eh1, rggen, fx68k, verilog-ethernet, litex, common-cells
- not on a hosted runner (recorded peak over 10,000 MB): caliptra (17 GB), pavona-egret (10 GB), pavona-dragonfly (11 GB), earlgrey (11 GB), caliptra-ss (27 GB), black-parrot (11 GB), rsd (10 GB), boom (12 GB), xiangshan (23 GB), xiangshan-gen (35 GB)
