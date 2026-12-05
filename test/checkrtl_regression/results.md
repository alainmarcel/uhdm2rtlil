# checkrtl on the top cores: recorded results

Written by `test/checkrtl_regression.py --update`; do not edit. The same data, with the details of each failure, is in `results.json`.

`checkrtl -rule all -mt max`, 32 threads, 121 GB, runs of 2026-12-05. Times in seconds of wall clock (Surelog for the elaboration; `read_uhdm`, `hierarchy` and `checkrtl` for the check), memory as the peak resident size in MB.

| core | design | top | status | flip-flop bits | violations | waived | elab s | elab MB | check s | check MB |
|---|---|---|---|---:|---:|---:|---:|---:|---:|---:|
| ibex | Ibex, ibex_top | `ibex_top` | ok | 2,050 | 367 | 0 | 2 | 361 | 0 | 130 |
| ibex-tracing | Ibex, ibex_top_tracing | `ibex_top_tracing` | ok | 3,552 | 494 | 0 | 3 | 402 | 2 | 307 |
| rp32-degu | rp32, r5p_degu_soc_top | `r5p_degu_soc_top` | ok | 1,123 | 395 | 0 | 1 | 143 | 0 | 96 |
| rp32-mouse | rp32, r5p_mouse_soc_top | `r5p_mouse_soc_top` | ok | 960 | 276 | 0 | 1 | 89 | 0 | 63 |
| rp32-vfriendly | rp32, soc_vfriendly | `r5p_degu_soc_top` | ok | 1,123 | 395 | 0 | 1 | 143 | 0 | 95 |
| cva6 | CVA6, cv64a6_imafdc_sv39 | `cva6` | ok | 176,483 | 1,669 | 0 | 8 | 1,238 | 30 | 2,704 |
| cva6-hpdcache | CVA6, cv64a6_imafdc_sv39_hpdcache | `cva6` | ok | 87,810 | 1,934 | 0 | 8 | 1,237 | 36 | 3,552 |
| cva6-hext | CVA6, cv64a6_imafdch_sv39 | `cva6` | ok | 178,274 | 1,531 | 0 | 8 | 1,238 | 30 | 2,707 |
| cva6-rv32 | CVA6, cv32a6_imac_sv32 | `cva6` | ok | 44,481 | 1,462 | 0 | 8 | 1,521 | 34 | 2,860 |
| earlgrey-surelog | OpenTitan Earlgrey (Surelog submodule copy), with its SDC and waivers | `top_earlgrey` | ok | 77,900 | 5,975 | 1,149 | 14 | 1,719 | 37 | 3,708 |
| black-parrot-unicore | BlackParrot (Surelog submodule copy), bp_unicore | `bp_unicore` | ok | 15,232 | 1,839 | 0 | 45 | 7,653 | 61 | 6,085 |
| caliptra | Caliptra, caliptra_top | `caliptra_top` | ok | 204,838 | 6,474 | 0 | 24 | 3,283 | 321 | 23,553 |
| pavona-egret | Pavona, top_egret | `top_egret` | ok | 149,451 | 13,530 | 0 | 66 | 5,317 | 318 | 10,126 |
| pavona-dragonfly | Pavona, top_dragonfly | `top_dragonfly` | ok | 176,385 | 11,628 | 0 | 83 | 6,303 | 488 | 12,027 |
| earlgrey | OpenTitan Earlgrey (lowRISC/opentitan) | `top_earlgrey` | ok | 154,181 | 13,961 | 0 | 82 | 5,473 | 645 | 11,471 |
| opentitan-otbn | OpenTitan IP, otbn | `otbn` | ok | 21,903 | 750 | 0 | 10 | 948 | 10 | 1,284 |
| opentitan-rv-core-ibex | OpenTitan IP, rv_core_ibex | `rv_core_ibex` | ok | 13,053 | 1,069 | 0 | 8 | 902 | 6 | 548 |
| caliptra-ss | Caliptra Subsystem, caliptra_ss_top_w_stub | `caliptra_ss_top_w_stub` | ok | 350,852 | 15,694 | 0 | 64 | 5,837 | 900 | 33,525 |
| adams-bridge | Adams Bridge, abr_top | `abr_top` | ok | 40,700 | 846 | 0 | 5 | 529 | 52 | 6,464 |
| black-parrot | BlackParrot, bp_processor | `bp_processor` | ok | 32,920 | 3,400 | 0 | 71 | 11,100 | 228 | 8,615 |
| scr1 | Syntacore SCR1, scr1_top_ahb | `scr1_top_ahb` | ok | 2,887 | 581 | 0 | 1 | 216 | 0 | 89 |
| veer-eh1 | VeeR EH1, veer_wrapper | `veer_wrapper` | ok | 15,512 | 1,022 | 0 | 5 | 524 | 4 | 368 |
| veer-eh2 | VeeR EH2, eh2_veer_wrapper | `eh2_veer_wrapper` | ok | 33,720 | 1,692 | 0 | 11 | 1,122 | 18 | 1,037 |
| veer-el2 | VeeR EL2, el2_veer_wrapper | `el2_veer_wrapper` | ok | 22,892 | 1,232 | 0 | 8 | 1,319 | 12 | 2,735 |
| veerwolf | VeeRwolf, veerwolf_core | `veerwolf_core` | ok | 26,134 | 1,669 | 0 | 8 | 872 | 8 | 1,006 |
| rsd | RSD, Main | `Main` | check failed | - | - | - | 59 | 10,541 | 174 | 9,234 |
| cve2 | CVE2, cve2_top_tracing | `cve2_top_tracing` | ok | 2,480 | 288 | 0 | 2 | 208 | 2 | 219 |
| cv32e40p | CV32E40P, cv32e40p_top | `cv32e40p_top` | ok | 2,613 | 425 | 0 | 3 | 390 | 1 | 160 |
| cv32e40x | CV32E40X, cv32e40x_core | `cv32e40x_core` | ok | 3,069 | 594 | 0 | 2 | 242 | 1 | 174 |
| cv32e40s | CV32E40S, cv32e40s_core | `cv32e40s_core` | ok | 3,495 | 769 | 0 | 3 | 292 | 2 | 244 |
| cv32e41p | CV32E41P, cv32e41p_core | `cv32e41p_core` | ok | 2,619 | 413 | 0 | 2 | 218 | 1 | 153 |
| core-v-mcu | CORE-V MCU, udma_subsystem | `udma_subsystem` | ok | 9,690 | 1,697 | 0 | 2 | 227 | 1 | 141 |
| cvw | CORE-V Wally, wallypipelinedsoc | `wallypipelinedsoc_cfg` | ok | 19,782 | 1,772 | 0 | 5 | 536 | 5 | 601 |
| cvfpu | CVFPU, fpnew_top | `fpnew_top` | ok | 4,086 | 829 | 0 | 4 | 396 | 6 | 800 |
| openc910 | OpenC910, rv_integration_platform | `rv_integration_platform` | ok | 262,631 | 13,707 | 0 | 35 | 5,002 | 41 | 3,109 |
| opene906 | OpenE906, soc | `soc` | ok | 15,887 | 2,822 | 0 | 6 | 1,229 | 4 | 535 |
| boom | BOOM, ExampleRocketSystem | `ExampleRocketSystem` | ok | 376,658 | 112,265 | 0 | 173 | 11,878 | 155 | 3,532 |
| rocket-chip | Rocket Chip, ExampleRocketSystem | `ExampleRocketSystem` | ok | 59,410 | 29,022 | 0 | 25 | 2,758 | 19 | 891 |
| gemmini | Gemmini, ExampleRocketSystem | `ExampleRocketSystem` | ok | 412,510 | 57,803 | 0 | 40 | 5,547 | 38 | 2,784 |
| xiangshan | XiangShan core (checked-in RTL), XSTop | `XSTop` | ok | 981,883 | 105,346 | 0 | 178 | 23,426 | 144 | 8,090 |
| xiangshan-gen | XiangShan core (generated), XSTop | `XSTop` | ok | 1,484,305 | 177,506 | 0 | 315 | 35,810 | 582 | 12,138 |
| xiangshan-lib | XS-Verilog-Library, fpdiv_scalar_r64 | `fpdiv_scalar_r64` | ok | 338 | 190 | 0 | 1 | 87 | 0 | 63 |
| openpiton | OpenPiton, chip | `chip` | ok | 671,036 | 45,024 | 0 | 36 | 4,156 | 38 | 3,105 |
| biriscv | biRISC-V, riscv_top | `riscv_top` | ok | 8,431 | 352 | 0 | 1 | 169 | 1 | 162 |
| zipcpu | ZipCPU, zipsystem | `zipsystem` | ok | 3,495 | 287 | 0 | 2 | 313 | 0 | 79 |
| hazard3 | Hazard3, hazard3_cpu_1port | `hazard3_cpu_1port` | ok | 868 | 324 | 0 | 1 | 194 | 0 | 135 |
| serv | SERV, servant | `servant` | ok | 287 | 261 | 0 | 1 | 92 | 0 | 53 |
| vexriscv | VexRiscv, VexRiscv | `VexRiscv` | ok | 2,916 | 577 | 0 | 1 | 136 | 0 | 70 |
| naxriscv | NaxRiscv, NaxRiscv | `NaxRiscv` | ok | 10,324 | 2,966 | 0 | 5 | 716 | 6 | 227 |
| litex | LiteX, sim | `sim` | ok | 2,676 | 690 | 0 | 1 | 133 | 0 | 69 |
| fx68k | fx68k, fx68k | `fx68k` | ok | 1,004 | 450 | 0 | 1 | 168 | 1 | 125 |
| pulpissimo | PULPissimo, fc_subsystem | `fc_subsystem` | ok | 8,223 | 1,349 | 0 | 6 | 832 | 4 | 485 |
| cheshire | Cheshire, cheshire_soc | `cheshire_soc_bound` | check failed | - | - | - | 17 | 2,420 | 13 | 2,161 |
| snitch | Snitch, snitch_cc | `snitch_cc` | ok | 2,889 | 509 | 0 | 12 | 1,423 | 12 | 505 |
| sonata-system | Sonata system, hyperram | `hyperram` | ok | 1,519 | 281 | 0 | 2 | 239 | 0 | 78 |
| nvdla | NVDLA, NV_NVDLA_partition_p | `NV_NVDLA_partition_p` | ok | 171,896 | 35,350 | 0 | 40 | 4,624 | 110 | 1,962 |
| vta | VTA, Core | `Core` | ok | 10,725 | 929 | 0 | 2 | 333 | 0 | 146 |
| tnoc | TNoC, tnoc_fabric | `tnoc_fabric` | check failed | - | - | - | 13 | 2,368 | 22 | 8,010 |
| rggen | RgGen, block_0 | `block_0` | ok | 913 | 1,171 | 0 | 1 | 161 | 2 | 244 |
| aib-phy | AIB PHY, aib_phy_top | `aib_phy_top` | ok | 445,668 | 27,673 | 0 | 35 | 5,047 | 40 | 5,627 |
| aib-protocols | AIB protocols, lpif | `lpif` | ok | 2,090 | 284 | 0 | 2 | 573 | 0 | 95 |
| axi | PULP AXI, axi_xp | `axi_xp_bound` | ok | 142 | 42 | 0 | 1 | 207 | 0 | 63 |
| apb | PULP APB, apb_cdc | `apb_cdc_bound` | ok | 484 | 54 | 0 | 1 | 72 | 0 | 50 |
| common-cells | PULP common_cells, cc_cdc_fifo_gray_clearable | `cc_cdc_fifo_gray_clearable` | ok | 88 | 66 | 0 | 0 | 62 | 0 | 49 |
| register-interface | PULP register_interface, axi_to_reg_v2 | `axi_to_reg_v2` | ok | 185 | 201 | 0 | 1 | 122 | 0 | 67 |
| verilog-ethernet | verilog-ethernet, udp_complete_64 | `udp_complete_64` | ok | 5,536 | 198 | 0 | 1 | 130 | 1 | 119 |
| verilog-pcie | verilog-pcie, pcie_us_if | `pcie_us_if` | ok | 10,490 | 233 | 0 | 1 | 106 | 0 | 87 |
| hdmi | hdl-util hdmi, hdmi | `hdmi` | ok | 551 | 116 | 0 | 0 | 64 | 0 | 96 |
| **65 of 68 checked** |  |  |  | 6,838,308 | 714,720 | 1,149 | 1,586 | 35,810 | 4,671 | 33,525 |

Not checked:

- rsd: check failed: ERROR: Module `Main' not found!
- cheshire: check failed: ERROR: Output port $paramod\cheshire_soc\Cfg=s32'00000000000000000000000000000000\ExtHartinfo=s32'00000000000000000000000000000000$typaram_1_1_1_2_1_220_86_220_86_220_86_220_86_1_1_1_1_1_1_1_1_1_1_1_1
- tnoc: check failed: ERROR: Could not find wire 'ready' for bit select

## Violations per rule

| core | xctrl | unused | dftscan | testability | cdc | depth | reconv | rststyle | dftx | dead | stuck | xsource | rstsync | cdcbus | rdc | dftclk | dftlatch | undriven | latch | portwidth | looppath | dftscore | oneclock | multidriven | clkdata | dftrst | rstenable | combloop | rstclk | fsm | clkedge | cdcdup | dftpulse | clkgate | initonly | casepragma | rstglitch |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| ibex | 83 | 25 | 100 | 127 |  | 21 |  |  | 4 |  |  |  |  |  |  | 1 |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| ibex-tracing | 85 | 53 | 159 | 132 |  | 22 |  |  | 8 |  | 5 | 20 |  |  |  | 1 |  | 1 |  |  |  | 6 |  |  |  |  |  | 1 |  |  |  |  |  |  | 1 |  |  |
| rp32-degu | 3 | 198 |  | 99 |  | 8 |  | 1 | 46 |  | 7 | 26 |  |  |  |  |  | 1 |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| rp32-mouse | 1 | 135 |  | 76 |  |  |  | 1 | 22 |  | 7 | 26 |  |  |  |  |  | 2 |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| rp32-vfriendly | 3 | 198 |  | 99 |  | 8 |  | 1 | 46 |  | 7 | 26 |  |  |  |  |  | 1 |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| cva6 | 69 | 742 |  | 640 |  | 71 |  | 40 | 18 | 2 | 11 | 30 |  |  |  |  | 4 | 21 |  |  |  | 6 |  | 12 |  |  | 2 |  |  | 1 |  |  |  |  |  |  |  |
| cva6-hpdcache | 69 | 796 |  | 843 |  | 84 |  | 24 | 19 | 5 | 11 | 31 |  |  |  |  | 3 | 32 |  |  |  | 6 |  | 6 |  |  | 4 |  |  | 1 |  |  |  |  |  |  |  |
| cva6-hext | 69 | 624 |  | 634 |  | 71 |  | 40 | 18 | 2 | 5 | 30 |  |  |  |  | 4 | 14 |  |  |  | 6 |  | 12 |  |  | 1 |  |  | 1 |  |  |  |  |  |  |  |
| cva6-rv32 |  | 688 |  | 612 |  | 65 |  | 16 | 3 | 3 | 9 | 1 |  |  |  |  | 3 | 42 |  | 2 |  | 6 |  | 6 |  |  | 5 |  |  | 1 |  |  |  |  |  |  |  |
| earlgrey-surelog | 672 | 382 | 1,583 | 2,415 | 260 | 191 | 52 | 165 | 45 | 45 | 2 | 2 | 4 | 75 | 38 | 18 |  |  |  |  |  | 6 | 12 |  |  | 2 |  |  |  | 2 |  |  | 2 | 2 |  |  |  |
| black-parrot-unicore | 109 | 597 |  | 1,057 |  | 29 |  |  | 17 | 4 |  | 15 |  |  |  |  |  | 3 |  |  |  | 6 |  |  |  |  | 1 |  |  |  | 1 |  |  |  |  |  |  |
| caliptra |  | 1,599 | 1,596 | 1,978 | 39 | 329 | 26 | 282 | 7 | 80 | 26 |  |  |  | 85 | 22 |  | 3 | 1 | 3 | 266 | 6 |  | 112 |  | 3 |  | 10 |  |  | 1 |  |  |  |  |  |  |
| pavona-egret | 14 | 1,087 | 3,281 | 4,817 | 1,647 | 920 | 807 | 312 | 81 | 90 |  | 1 | 7 | 274 | 133 | 18 |  | 1 |  | 1 |  | 6 | 9 | 5 | 1 | 7 | 5 |  |  | 5 |  |  | 1 |  |  |  |  |
| pavona-dragonfly | 15 | 1,039 | 2,667 | 4,512 | 1,027 | 1,065 | 593 | 206 | 61 | 64 |  | 1 | 4 | 244 | 92 | 9 |  | 1 |  | 1 |  | 6 | 4 | 1 |  | 6 | 3 |  |  | 6 |  |  | 1 |  |  |  |  |
| earlgrey | 23 | 1,026 | 3,405 | 4,929 | 1,716 | 929 | 1,082 | 296 | 58 | 93 |  | 3 | 7 | 207 | 129 | 18 |  |  |  | 2 |  | 6 | 11 | 2 | 1 | 7 | 5 |  |  | 5 |  |  | 1 |  |  |  |  |
| opentitan-otbn | 23 | 119 |  | 521 |  | 63 |  | 10 | 4 | 4 |  |  |  |  |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| opentitan-rv-core-ibex |  | 102 | 394 | 440 | 1 | 86 |  | 10 | 9 | 2 |  | 2 |  |  | 12 | 1 |  | 2 |  | 1 |  | 6 |  |  |  | 1 |  |  |  |  |  |  |  |  |  |  |  |
| caliptra-ss |  | 3,942 | 2,925 | 4,062 | 2,346 | 741 | 70 | 425 | 46 | 635 | 30 |  | 7 | 106 | 62 | 53 |  | 79 | 2 | 5 | 4 | 6 | 1 | 112 |  | 7 |  | 16 |  | 1 | 2 | 9 |  |  |  |  |  |
| adams-bridge |  | 242 |  | 458 |  | 7 |  | 112 | 2 | 2 | 16 |  |  |  |  |  |  |  |  |  |  | 6 |  |  |  |  |  | 1 |  |  |  |  |  |  |  |  |  |
| black-parrot | 221 | 1,555 | 3 | 1,444 |  | 118 |  |  | 26 | 5 | 1 | 15 |  |  |  | 1 | 2 | 3 |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| scr1 | 179 | 25 | 158 | 171 | 2 | 18 |  | 7 | 4 |  |  | 4 | 1 |  |  | 1 |  |  |  |  |  | 6 | 1 |  |  | 2 |  |  |  |  | 2 |  |  |  |  |  |  |
| veer-eh1 |  | 458 | 43 | 340 | 11 | 80 | 7 | 2 | 3 | 33 |  | 3 |  |  | 4 |  |  | 29 |  |  |  | 6 |  |  |  | 2 |  |  |  |  | 1 |  |  |  |  |  |  |
| veer-eh2 |  | 873 | 52 | 439 | 12 | 164 | 8 | 2 | 4 | 50 |  | 4 |  |  | 4 |  |  | 67 |  | 4 |  | 6 |  |  |  | 2 |  |  |  |  | 1 |  |  |  |  |  |  |
| veer-el2 |  | 496 | 48 | 402 | 10 | 174 | 7 | 2 |  | 40 |  |  |  |  | 4 |  |  | 39 |  | 1 |  | 6 |  |  |  | 2 |  |  |  |  | 1 |  |  |  |  |  |  |
| veerwolf | 13 | 762 |  | 581 |  | 174 |  | 24 | 4 | 47 | 1 | 3 |  |  |  |  |  | 52 |  | 1 |  | 6 |  |  |  |  |  |  |  | 1 |  |  |  |  |  |  |  |
| cve2 |  | 49 | 65 | 135 |  | 19 |  |  | 2 |  |  |  |  |  |  | 1 | 1 | 7 | 1 |  |  | 6 |  |  |  |  |  | 1 |  |  |  |  |  |  | 1 |  |  |
| cv32e40p |  | 144 | 136 | 127 |  | 4 |  | 2 |  |  | 2 |  |  |  |  | 1 |  | 3 |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| cv32e40x |  | 209 | 134 | 205 |  | 20 |  | 8 |  |  | 1 | 5 |  |  |  | 1 |  |  |  | 4 |  | 6 |  | 1 |  |  |  |  |  |  |  |  |  |  |  |  |  |
| cv32e40s |  | 307 | 139 | 278 |  | 26 |  | 8 |  |  | 2 | 1 |  |  |  | 2 |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| cv32e41p |  | 135 | 136 | 123 |  | 4 |  | 2 | 1 |  | 4 |  |  |  |  | 1 |  | 1 |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| core-v-mcu |  | 146 | 629 | 368 | 267 |  | 52 | 42 | 2 | 2 | 6 |  | 3 | 142 |  | 11 |  | 15 |  |  |  | 6 | 1 |  |  |  |  |  |  | 2 | 3 |  |  |  |  |  |  |
| cvw | 30 | 443 |  | 1,105 |  | 128 |  | 2 | 6 | 3 | 6 | 26 |  |  |  |  |  | 5 |  | 7 |  | 6 |  |  |  |  | 4 |  |  |  | 1 |  |  |  |  |  |  |
| cvfpu |  | 363 |  | 405 |  | 1 |  | 8 | 14 | 2 |  | 30 |  |  |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| openc910 | 97 | 1,504 | 8,427 | 2,233 | 35 | 18 | 1 | 412 | 237 | 21 | 25 | 439 |  |  | 213 | 6 |  |  | 1 |  |  | 6 | 2 | 2 |  | 13 | 9 |  |  | 2 | 2 | 2 |  |  |  |  |  |
| opene906 | 178 | 750 | 131 | 1,108 | 17 | 60 | 57 | 164 | 247 | 2 | 7 | 55 | 1 | 19 |  | 2 | 3 | 2 | 4 |  |  | 6 |  |  |  | 2 | 2 |  |  | 3 | 2 |  |  |  |  |  |  |
| boom | 22,534 | 85,143 | 3 | 2,002 | 1,881 | 189 | 167 |  | 70 | 28 | 194 | 21 | 1 |  |  |  |  | 2 |  | 23 |  | 6 |  |  |  | 1 |  |  |  |  |  |  |  |  |  |  |  |
| rocket-chip | 4,677 | 21,784 | 3 | 1,054 | 1,225 | 16 | 155 |  | 14 | 19 | 61 | 4 | 1 |  |  |  |  | 2 |  |  |  | 6 |  |  |  | 1 |  |  |  |  |  |  |  |  |  |  |  |
| gemmini | 14,627 | 36,239 | 3 | 1,870 | 4,582 | 53 | 155 |  | 36 | 20 | 192 | 6 | 1 |  |  |  |  | 2 |  | 10 |  | 6 |  |  |  | 1 |  |  |  |  |  |  |  |  |  |  |  |
| xiangshan | 53,561 | 19,720 | 23,079 | 7,815 | 4 | 245 |  | 36 | 246 | 72 | 330 |  |  | 3 | 18 | 31 |  |  |  | 178 |  | 6 | 1 |  |  | 1 |  |  |  |  |  |  |  |  |  |  |  |
| xiangshan-gen | 106,674 | 21,200 | 39,832 | 8,415 | 4 | 298 |  | 40 | 319 | 72 | 423 |  |  | 3 | 18 | 48 |  |  |  | 151 |  | 6 | 1 |  |  | 1 | 1 |  |  |  |  |  |  |  |  |  |  |
| xiangshan-lib | 93 | 59 |  | 32 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| openpiton | 2,829 | 863 | 39,366 | 497 | 65 | 1,152 | 33 |  | 71 | 11 | 1 | 17 | 2 |  |  | 64 | 2 | 33 | 3 |  |  | 6 | 3 |  |  | 2 | 2 |  |  | 2 |  |  |  |  |  |  |  |
| biriscv |  | 161 |  | 160 |  | 9 |  | 9 | 7 |  |  |  |  |  |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| zipcpu | 66 | 29 |  | 155 |  |  |  | 3 | 5 |  | 10 |  |  |  |  |  |  |  |  |  |  | 6 |  |  |  |  | 13 |  |  |  |  |  |  |  |  |  |  |
| hazard3 |  | 86 |  | 71 | 130 | 3 |  |  | 4 |  | 21 | 1 | 1 |  |  |  |  |  |  |  |  | 6 | 1 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| serv | 119 | 30 |  | 102 |  |  |  |  | 3 |  |  | 1 |  |  |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| vexriscv | 320 | 127 |  | 18 |  |  |  |  | 26 |  | 3 | 15 |  |  | 64 |  |  |  |  |  |  | 4 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| naxriscv | 2,119 | 455 |  | 90 |  |  |  |  | 180 |  | 18 | 97 |  |  |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  | 1 |  |  |  |  |  |  |  |
| litex | 429 | 184 |  | 24 |  |  |  |  | 26 |  | 4 | 16 |  |  |  |  |  | 2 |  |  |  | 5 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| fx68k | 256 | 32 |  | 95 |  |  |  |  | 21 |  |  | 20 |  |  |  |  |  |  |  |  |  | 6 |  |  |  |  | 20 |  |  |  |  |  |  |  |  |  |  |
| pulpissimo | 46 | 496 | 149 | 472 |  | 26 |  | 50 | 6 | 1 | 4 | 2 |  |  |  | 1 | 65 | 19 |  | 3 |  | 6 |  | 1 |  |  | 2 |  |  |  |  |  |  |  |  |  |  |
| snitch |  | 204 |  | 178 | 49 |  |  | 28 | 6 |  | 1 | 2 | 1 |  |  |  |  | 9 |  | 11 |  | 6 |  | 9 |  |  |  | 4 |  |  |  |  |  |  |  | 1 |  |
| sonata-system | 19 | 60 |  | 113 | 14 |  |  | 6 | 6 |  | 16 |  |  | 28 |  |  |  | 3 |  |  |  | 6 | 4 |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |
| nvdla | 15,375 | 2,706 | 13,459 | 1,745 |  | 3 |  | 38 | 410 | 54 |  | 419 |  |  |  | 103 | 480 | 41 | 489 |  |  | 6 |  | 14 |  | 2 |  | 4 | 1 |  |  |  |  |  |  |  | 1 |
| vta | 439 | 214 |  | 255 |  |  |  |  | 3 |  |  |  |  |  |  |  |  |  |  |  |  | 6 |  |  |  |  | 12 |  |  |  |  |  |  |  |  |  |  |
| rggen |  | 593 |  | 556 |  |  |  | 16 |  |  |  |  |  |  |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| aib-phy | 4 | 432 | 9,355 | 441 | 13,374 | 24 | 1,440 | 17 | 4 | 42 | 6 | 5 | 1,276 | 96 |  | 423 | 1 | 10 | 10 | 16 | 126 | 6 | 265 | 6 | 149 | 55 | 1 | 26 | 60 |  | 3 |  |  |  |  |  |  |
| aib-protocols |  | 210 |  | 57 |  |  |  | 9 |  | 2 |  |  |  |  |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| axi |  | 16 |  | 18 |  |  |  |  |  |  |  |  |  |  |  |  |  | 2 |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| apb |  | 1 |  | 42 |  |  |  | 4 |  |  |  |  |  |  |  |  |  |  |  |  |  | 6 | 1 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| common-cells |  | 1 |  | 51 |  |  | 2 | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| register-interface |  | 82 |  | 65 |  | 1 |  | 10 | 14 | 2 |  |  |  |  |  |  |  | 5 |  | 13 |  | 6 |  | 3 |  |  |  |  |  |  |  |  |  |  |  |  |  |
| verilog-ethernet |  | 72 |  | 101 |  |  |  |  | 13 | 1 | 3 |  |  |  |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  | 2 |  |  |  |  |  |  |  |
| verilog-pcie |  | 116 |  | 60 |  |  |  |  | 45 |  |  |  |  |  |  |  | 3 |  | 3 |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| hdmi |  | 26 |  | 61 | 4 | 2 |  |  | 3 |  | 5 | 3 |  |  |  |  |  | 3 |  |  |  | 6 | 2 |  |  |  |  |  |  | 1 |  |  |  |  |  |  |  |
| **total** | 226,143 | 213,154 | 151,460 | 64,530 | 28,722 | 7,739 | 4,714 | 2,898 | 2,602 | 1,560 | 1,483 | 1,428 | 1,317 | 1,197 | 876 | 838 | 571 | 559 | 514 | 437 | 396 | 387 | 319 | 304 | 151 | 120 | 98 | 63 | 61 | 37 | 20 | 11 | 5 | 2 | 2 | 1 | 1 |

## The recorded violations

`expected/<core>.json`: 68 files, 9.5 MB, the first 1,000 violations of each rule. A run is compared with them, and any difference fails it.

## Nightly rotation

The cores whose peak is under 10,000 MB, over 7 nights (`--plan`):

- Monday (about 3 min): nvdla, pulpissimo, cv32e40x, biriscv, hazard3, litex, apb
- Tuesday (about 3 min): black-parrot-unicore, cva6, opentitan-rv-core-ibex, cv32e40s, aib-protocols, vta, vexriscv, common-cells
- Wednesday (about 3 min): gemmini, cva6-hext, cheshire, cvw, veer-eh1, zipcpu, register-interface, hdmi
- Thursday (about 3 min): openc910, cva6-rv32, opentitan-otbn, veer-el2, cve2, rggen, cv32e41p, scr1, xiangshan-lib
- Friday (about 3 min): aib-phy, rocket-chip, snitch, veerwolf, ibex-tracing, fx68k, verilog-ethernet, rp32-degu, serv
- Saturday (about 3 min): openpiton, cva6-hpdcache, veer-eh2, opene906, cv32e40p, ibex, sonata-system, rp32-vfriendly, rp32-mouse
- Sunday (about 3 min): adams-bridge, earlgrey-surelog, tnoc, naxriscv, cvfpu, core-v-mcu, axi, verilog-pcie
- not on a hosted runner (recorded peak over 10,000 MB): caliptra (23 GB), pavona-egret (10 GB), pavona-dragonfly (12 GB), earlgrey (11 GB), caliptra-ss (33 GB), black-parrot (11 GB), rsd (10 GB), boom (12 GB), xiangshan (23 GB), xiangshan-gen (35 GB)
