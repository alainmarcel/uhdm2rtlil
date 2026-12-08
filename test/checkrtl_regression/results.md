# checkrtl on the top cores: recorded results

Written by `test/checkrtl_regression.py --update`; do not edit. The same data, with the details of each failure, is in `results.json`.

`checkrtl -rule all -mt max`, 32 threads, 121 GB, runs of 2026-12-08. Times in seconds of wall clock (Surelog for the elaboration; `read_uhdm`, `hierarchy` and `checkrtl` for the check), memory as the peak resident size in MB.

| core | design | top | status | flip-flop bits | DFT score | violations | waived | elab s | elab MB | check s | check MB |
|---|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| ibex | Ibex, ibex_top | `ibex_top` | ok | 2,050 | 38 | 310 | 0 | 2 | 361 | 0 | 130 |
| ibex-tracing | Ibex, ibex_top_tracing | `ibex_top_tracing` | ok | 3,552 | 40 | 437 | 0 | 3 | 403 | 2 | 312 |
| rp32-degu | rp32, r5p_degu_soc_top | `r5p_degu_soc_top` | ok | 1,123 | 72 | 409 | 0 | 1 | 143 | 0 | 93 |
| rp32-mouse | rp32, r5p_mouse_soc_top | `r5p_mouse_soc_top` | ok | 960 | 70 | 287 | 0 | 1 | 89 | 0 | 65 |
| rp32-vfriendly | rp32, soc_vfriendly | `r5p_degu_soc_top` | ok | 1,123 | 72 | 409 | 0 | 1 | 144 | 0 | 94 |
| cva6 | CVA6, cv64a6_imafdc_sv39 | `cva6` | ok | 176,483 | 90 | 1,592 | 0 | 8 | 1,238 | 56 | 3,768 |
| cva6-hpdcache | CVA6, cv64a6_imafdc_sv39_hpdcache | `cva6` | ok | 88,346 | 89 | 1,868 | 0 | 8 | 1,238 | 56 | 3,415 |
| cva6-hext | CVA6, cv64a6_imafdch_sv39 | `cva6` | ok | 178,274 | 90 | 1,453 | 0 | 8 | 1,239 | 58 | 3,530 |
| cva6-rv32 | CVA6, cv32a6_imac_sv32 | `cva6` | ok | 44,457 | 89 | 1,458 | 0 | 8 | 1,522 | 41 | 2,838 |
| earlgrey-surelog | OpenTitan Earlgrey (Surelog submodule copy), with its SDC and waivers | `top_earlgrey` | ok | 77,900 | 42 | 5,429 | 1,149 | 14 | 1,719 | 102 | 3,706 |
| black-parrot-unicore | BlackParrot (Surelog submodule copy), bp_unicore | `bp_unicore` | ok | 15,232 | 83 | 1,811 | 0 | 45 | 7,653 | 66 | 6,085 |
| caliptra | Caliptra, caliptra_top | `caliptra_top` | ok | 204,838 | 36 | 6,095 | 0 | 24 | 3,282 | 417 | 16,826 |
| pavona-egret | Pavona, top_egret | `top_egret` | ok | 149,451 | 42 | 13,678 | 0 | 63 | 5,302 | 437 | 10,202 |
| pavona-dragonfly | Pavona, top_dragonfly | `top_dragonfly` | ok | 176,385 | 42 | 11,758 | 0 | 81 | 6,243 | 590 | 11,573 |
| earlgrey | OpenTitan Earlgrey (lowRISC/opentitan) | `top_earlgrey` | ok | 154,181 | 42 | 14,112 | 0 | 79 | 5,514 | 762 | 9,356 |
| opentitan-otbn | OpenTitan IP, otbn | `otbn` | ok | 21,903 | 92 | 828 | 0 | 10 | 951 | 10 | 1,218 |
| opentitan-rv-core-ibex | OpenTitan IP, rv_core_ibex | `rv_core_ibex` | ok | 13,053 | 50 | 1,074 | 0 | 8 | 902 | 6 | 549 |
| caliptra-ss | Caliptra Subsystem, caliptra_ss_top_w_stub | `caliptra_ss_top_w_stub` | ok | 352,696 | 43 | 15,677 | 0 | 64 | 5,842 | 1,039 | 28,055 |
| adams-bridge | Adams Bridge, abr_top | `abr_top` | ok | 40,700 | 87 | 847 | 0 | 5 | 530 | 222 | 6,122 |
| black-parrot | BlackParrot, bp_processor | `bp_processor` | ok | 32,920 | 73 | 3,278 | 0 | 72 | 11,100 | 224 | 8,615 |
| scr1 | Syntacore SCR1, scr1_top_ahb | `scr1_top_ahb` | ok | 2,887 | 43 | 450 | 0 | 1 | 217 | 0 | 90 |
| veer-eh1 | VeeR EH1, veer_wrapper | `veer_wrapper` | ok | 15,512 | 42 | 1,024 | 0 | 5 | 524 | 4 | 372 |
| veer-eh2 | VeeR EH2, eh2_veer_wrapper | `eh2_veer_wrapper` | ok | 33,720 | 41 | 1,694 | 0 | 11 | 1,123 | 18 | 1,037 |
| veer-el2 | VeeR EL2, el2_veer_wrapper | `el2_veer_wrapper` | ok | 22,892 | 42 | 1,229 | 0 | 8 | 1,332 | 11 | 2,776 |
| veerwolf | VeeRwolf, veerwolf_core | `veerwolf_core` | ok | 26,134 | 91 | 1,688 | 0 | 8 | 873 | 7 | 1,015 |
| rsd | RSD, Main | `Main` | check failed | - | - | - | - | 59 | 10,543 | 171 | 9,234 |
| cve2 | CVE2, cve2_top_tracing | `cve2_top_tracing` | ok | 2,480 | 41 | 289 | 0 | 2 | 209 | 2 | 212 |
| cv32e40p | CV32E40P, cv32e40p_top | `cv32e40p_top` | ok | 2,613 | 34 | 425 | 0 | 3 | 391 | 1 | 144 |
| cv32e40x | CV32E40X, cv32e40x_core | `cv32e40x_core` | ok | 3,069 | 38 | 580 | 0 | 2 | 243 | 1 | 175 |
| cv32e40s | CV32E40S, cv32e40s_core | `cv32e40s_core` | ok | 3,495 | 43 | 763 | 0 | 3 | 293 | 2 | 241 |
| cv32e41p | CV32E41P, cv32e41p_core | `cv32e41p_core` | ok | 2,619 | 35 | 413 | 0 | 2 | 219 | 1 | 139 |
| core-v-mcu | CORE-V MCU, udma_subsystem | `udma_subsystem` | ok | 9,690 | 39 | 1,697 | 0 | 2 | 227 | 1 | 142 |
| cvw | CORE-V Wally, wallypipelinedsoc | `wallypipelinedsoc_cfg` | ok | 19,782 | 85 | 1,805 | 0 | 8 | 536 | 5 | 599 |
| cvfpu | CVFPU, fpnew_top | `fpnew_top` | ok | 4,086 | 68 | 835 | 0 | 4 | 397 | 6 | 798 |
| openc910 | OpenC910, rv_integration_platform | `rv_integration_platform` | ok | 262,631 | 35 | 13,820 | 0 | 35 | 5,003 | 43 | 3,089 |
| opene906 | OpenE906, soc | `soc` | ok | 15,887 | 79 | 3,024 | 0 | 6 | 1,230 | 4 | 536 |
| boom | BOOM, ExampleRocketSystem | `ExampleRocketSystem` | ok | 376,658 | 86 | 133,012 | 0 | 173 | 11,879 | 159 | 3,563 |
| rocket-chip | Rocket Chip, ExampleRocketSystem | `ExampleRocketSystem` | ok | 59,410 | 74 | 27,559 | 0 | 24 | 2,759 | 18 | 881 |
| gemmini | Gemmini, ExampleRocketSystem | `ExampleRocketSystem` | ok | 412,510 | 66 | 62,529 | 0 | 41 | 5,547 | 37 | 2,755 |
| xiangshan | XiangShan core (checked-in RTL), XSTop | `XSTop` | ok | 981,883 | 75 | 103,065 | 0 | 182 | 23,426 | 151 | 8,044 |
| xiangshan-gen | XiangShan core (generated), XSTop | `XSTop` | ok | 1,484,305 | 74 | 173,679 | 0 | 341 | 35,810 | 607 | 12,002 |
| xiangshan-lib | XS-Verilog-Library, fpdiv_scalar_r64 | `fpdiv_scalar_r64` | ok | 338 | 77 | 119 | 0 | 1 | 87 | 0 | 65 |
| openpiton | OpenPiton, chip | `chip` | ok | 671,036 | 36 | 42,535 | 0 | 36 | 4,173 | 40 | 3,195 |
| biriscv | biRISC-V, riscv_top | `riscv_top` | ok | 8,431 | 78 | 357 | 0 | 1 | 168 | 2 | 164 |
| zipcpu | ZipCPU, zipsystem | `zipsystem` | ok | 3,495 | 81 | 328 | 0 | 2 | 313 | 0 | 80 |
| hazard3 | Hazard3, hazard3_cpu_1port | `hazard3_cpu_1port` | ok | 868 | 79 | 326 | 0 | 1 | 194 | 0 | 137 |
| serv | SERV, servant | `servant` | ok | 287 | 92 | 198 | 0 | 1 | 92 | 0 | 52 |
| vexriscv | VexRiscv, VexRiscv | `VexRiscv` | ok | 2,916 | 75 | 647 | 0 | 1 | 136 | 0 | 71 |
| naxriscv | NaxRiscv, NaxRiscv | `NaxRiscv` | ok | 10,324 | 52 | 2,470 | 0 | 5 | 716 | 6 | 228 |
| litex | LiteX, sim | `sim` | ok | 2,676 | 74 | 525 | 0 | 1 | 134 | 0 | 72 |
| fx68k | fx68k, fx68k | `fx68k` | ok | 1,004 | 65 | 314 | 0 | 1 | 168 | 1 | 125 |
| pulpissimo | PULPissimo, fc_subsystem | `fc_subsystem` | ok | 8,223 | 68 | 1,327 | 0 | 7 | 831 | 4 | 474 |
| cheshire | Cheshire, cheshire_soc | `cheshire_soc_bound` | check failed | - | - | - | - | 17 | 2,421 | 13 | 2,176 |
| snitch | Snitch, snitch_cc | `snitch_cc` | ok | 2,889 | 88 | 519 | 0 | 12 | 1,424 | 12 | 485 |
| sonata-system | Sonata system, hyperram | `hyperram` | ok | 1,519 | 85 | 293 | 0 | 2 | 239 | 0 | 78 |
| nvdla | NVDLA, NV_NVDLA_partition_p | `NV_NVDLA_partition_p` | ok | 171,896 | 36 | 20,159 | 0 | 41 | 4,624 | 110 | 1,977 |
| vta | VTA, Core | `Core` | ok | 10,725 | 94 | 903 | 0 | 2 | 334 | 1 | 146 |
| tnoc | TNoC, tnoc_fabric | `tnoc_fabric` | ok | 117,486 | 95 | 472 | 0 | 13 | 2,393 | 55 | 10,466 |
| rggen | RgGen, block_0 | `block_0` | ok | 913 | 96 | 1,238 | 0 | 1 | 161 | 2 | 245 |
| aib-phy | AIB PHY, aib_phy_top | `aib_phy_top` | ok | 449,220 | 38 | 27,742 | 0 | 36 | 5,004 | 40 | 5,627 |
| aib-protocols | AIB protocols, lpif | `lpif` | ok | 2,090 | 96 | 284 | 0 | 2 | 573 | 0 | 93 |
| axi | PULP AXI, axi_xp | `axi_xp_bound` | ok | 142 | 99 | 42 | 0 | 2 | 207 | 0 | 62 |
| apb | PULP APB, apb_cdc | `apb_cdc_bound` | ok | 484 | 94 | 54 | 0 | 1 | 72 | 0 | 50 |
| common-cells | PULP common_cells, cc_cdc_fifo_gray_clearable | `cc_cdc_fifo_gray_clearable` | ok | 88 | 93 | 66 | 0 | 0 | 63 | 0 | 49 |
| register-interface | PULP register_interface, axi_to_reg_v2 | `axi_to_reg_v2` | ok | 185 | 79 | 201 | 0 | 1 | 122 | 0 | 68 |
| verilog-ethernet | verilog-ethernet, udp_complete_64 | `udp_complete_64` | ok | 5,536 | 89 | 202 | 0 | 1 | 130 | 1 | 118 |
| verilog-pcie | verilog-pcie, pcie_us_if | `pcie_us_if` | ok | 10,490 | 76 | 234 | 0 | 1 | 106 | 0 | 88 |
| hdmi | hdl-util hdmi, hdmi | `hdmi` | ok | 551 | 97 | 120 | 0 | 0 | 64 | 0 | 106 |
| wireguard-fpga | WireGuard FPGA (chili-chips), top | `top` | ok | 28,616 | 79 | 1,522 | 0 | 4 | 589 | 2 | 384 |
| **67 of 69 checked** |  |  |  | 6,990,318 |  | 715,587 | 1,149 | 1,618 | 35,810 | 5,629 | 28,055 |

Not checked:

- rsd: check failed: ERROR: Module `Main' not found!
- cheshire: check failed: ERROR: Output port $paramod\cheshire_soc\Cfg=s32'00000000000000000000000000000000\ExtHartinfo=s32'00000000000000000000000000000000$typaram_1_1_1_2_1_220_86_220_86_220_86_220_86_1_1_1_1_1_1_1_1_1_1_1_1

## Violations per rule

| core | unused | dftnoreset | dftscan | testability | cdc | xctrl | depth | reconv | rststyle | dftx | dead | stuck | xsource | rstsync | cdcbus | rdc | dftclk | dftlatch | undriven | latch | dftscore | oneclock | clkdata | rstenable | looppath | dftrst | portwidth | rstclk | combloop | fsm | multidriven | clkedge | cdcdup | dftpulse | clkgate | initonly | casepragma | rstglitch |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| ibex | 25 | 17 | 100 | 127 |  | 9 | 21 |  |  | 4 |  |  |  |  |  |  | 1 |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| ibex-tracing | 53 | 18 | 159 | 132 |  | 10 | 22 |  |  | 8 |  | 5 | 20 |  |  |  | 1 |  | 1 |  | 6 |  |  |  |  |  |  |  | 1 |  |  |  |  |  |  | 1 |  |  |
| rp32-degu | 198 | 16 |  | 99 |  | 1 | 8 |  | 1 | 46 |  | 7 | 26 |  |  |  |  |  | 1 |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| rp32-mouse | 135 | 11 |  | 76 |  | 1 |  |  | 1 | 22 |  | 7 | 26 |  |  |  |  |  | 2 |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| rp32-vfriendly | 198 | 16 |  | 99 |  | 1 | 8 |  | 1 | 46 |  | 7 | 26 |  |  |  |  |  | 1 |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| cva6 | 742 | 4 |  | 640 |  |  | 71 |  | 40 | 18 | 2 | 11 | 30 |  |  |  |  | 4 | 21 |  | 6 |  |  | 2 |  |  |  |  |  | 1 |  |  |  |  |  |  |  |  |
| cva6-hpdcache | 792 | 8 |  | 843 |  |  | 85 |  | 24 | 27 | 5 | 11 | 31 |  |  |  |  | 3 | 28 |  | 6 |  |  | 4 |  |  |  |  |  | 1 |  |  |  |  |  |  |  |  |
| cva6-hext | 624 | 3 |  | 634 |  |  | 71 |  | 40 | 18 | 2 | 5 | 30 |  |  |  |  | 4 | 14 |  | 6 |  |  | 1 |  |  |  |  |  | 1 |  |  |  |  |  |  |  |  |
| cva6-rv32 | 680 | 7 |  | 612 |  |  | 66 |  | 16 | 11 | 3 | 9 | 1 |  |  |  |  | 3 | 38 |  | 6 |  |  | 5 |  |  |  |  |  | 1 |  |  |  |  |  |  |  |  |
| earlgrey-surelog | 382 | 111 | 1,583 | 2,415 | 260 | 13 | 191 | 52 | 165 | 45 | 45 | 2 | 2 | 4 | 75 | 38 | 18 |  |  |  | 6 | 12 |  |  |  | 2 | 2 |  |  | 2 |  |  |  | 2 | 2 |  |  |  |
| black-parrot-unicore | 597 | 78 |  | 1,057 |  |  | 29 |  |  | 17 | 4 |  | 15 |  |  |  |  |  | 3 |  | 6 |  |  | 1 |  |  | 3 |  |  |  |  | 1 |  |  |  |  |  |  |
| caliptra | 1,599 | 9 | 1,596 | 1,978 | 36 |  | 337 | 23 | 282 | 7 | 80 | 26 |  |  |  | 87 | 22 |  |  | 1 | 6 |  |  |  |  | 3 | 2 |  |  |  |  | 1 |  |  |  |  |  |  |
| pavona-egret | 1,087 | 165 | 3,281 | 4,817 | 1,647 | 5 | 920 | 807 | 312 | 80 | 90 |  |  | 7 | 274 | 133 | 18 |  | 1 |  | 6 | 9 | 1 | 5 |  | 7 |  |  |  | 5 |  |  |  | 1 |  |  |  |  |
| pavona-dragonfly | 1,039 | 157 | 2,667 | 4,512 | 1,019 | 6 | 1,065 | 586 | 206 | 60 | 64 |  |  | 4 | 245 | 92 | 9 |  | 1 |  | 6 | 4 |  | 3 |  | 6 |  |  |  | 6 |  |  |  | 1 |  |  |  |  |
| earlgrey | 1,026 | 178 | 3,405 | 4,929 | 1,711 | 5 | 929 | 1,082 | 296 | 57 | 93 |  | 2 | 7 | 207 | 129 | 18 |  |  |  | 6 | 11 | 1 | 5 |  | 7 | 2 |  |  | 5 |  |  |  | 1 |  |  |  |  |
| opentitan-otbn | 119 | 96 |  | 521 |  | 5 | 63 |  | 10 | 4 | 4 |  |  |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| opentitan-rv-core-ibex | 102 | 6 | 394 | 440 | 1 |  | 86 |  | 10 | 9 | 2 |  | 2 |  |  | 12 | 1 |  | 2 |  | 6 |  |  |  |  | 1 |  |  |  |  |  |  |  |  |  |  |  |  |
| caliptra-ss | 3,934 | 63 | 2,929 | 4,066 | 2,383 |  | 747 | 63 | 429 | 46 | 635 | 30 |  | 7 | 106 | 62 | 53 |  | 76 | 2 | 6 | 1 |  |  |  | 7 | 19 |  | 1 | 1 |  | 2 | 9 |  |  |  |  |  |
| adams-bridge | 242 | 1 |  | 458 |  |  | 7 |  | 112 | 2 | 2 | 16 |  |  |  |  |  |  |  |  | 6 |  |  |  |  |  | 1 |  |  |  |  |  |  |  |  |  |  |  |
| black-parrot | 1,555 | 96 | 3 | 1,444 |  | 1 | 118 |  |  | 26 | 5 | 1 | 15 |  |  |  | 1 | 2 | 3 |  | 6 |  |  |  |  |  | 2 |  |  |  |  |  |  |  |  |  |  |  |
| scr1 | 25 | 34 | 158 | 171 | 2 | 14 | 18 |  | 7 | 4 |  |  | 4 | 1 |  |  | 1 |  |  |  | 6 | 1 |  |  |  | 2 |  |  |  |  |  | 2 |  |  |  |  |  |  |
| veer-eh1 | 458 | 4 | 43 | 340 | 11 |  | 80 | 7 | 2 | 3 | 33 |  | 3 |  |  | 4 |  |  | 27 |  | 6 |  |  |  |  | 2 |  |  |  |  |  | 1 |  |  |  |  |  |  |
| veer-eh2 | 873 | 5 | 52 | 439 | 12 |  | 164 | 8 | 2 | 4 | 50 |  | 4 |  |  | 4 |  |  | 64 |  | 6 |  |  |  |  | 2 | 4 |  |  |  |  | 1 |  |  |  |  |  |  |
| veer-el2 | 496 | 1 | 48 | 402 | 10 |  | 174 | 7 | 2 |  | 40 |  |  |  |  | 4 |  |  | 36 |  | 6 |  |  |  |  | 2 |  |  |  |  |  | 1 |  |  |  |  |  |  |
| veerwolf | 762 | 31 |  | 581 |  | 5 | 174 |  | 24 | 4 | 47 | 1 | 3 |  |  |  |  |  | 49 |  | 6 |  |  |  |  |  |  |  |  | 1 |  |  |  |  |  |  |  |  |
| cve2 | 49 |  | 65 | 135 |  |  | 19 |  |  | 2 |  |  |  |  |  |  | 1 | 1 | 7 | 1 | 6 |  |  |  |  |  | 1 |  | 1 |  |  |  |  |  |  | 1 |  |  |
| cv32e40p | 144 |  | 136 | 127 |  |  | 4 |  | 2 |  |  | 2 |  |  |  |  | 1 |  | 3 |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| cv32e40x | 205 |  | 134 | 205 |  |  | 20 |  | 8 |  |  | 1 |  |  |  |  | 1 |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| cv32e40s | 302 |  | 139 | 278 |  |  | 26 |  | 8 |  |  | 2 |  |  |  |  | 2 |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| cv32e41p | 135 |  | 136 | 123 |  |  | 4 |  | 2 | 1 |  | 4 |  |  |  |  | 1 |  | 1 |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| core-v-mcu | 146 |  | 629 | 368 | 267 |  |  | 52 | 42 | 2 | 2 | 6 |  | 3 | 142 |  | 11 |  | 15 |  | 6 | 1 |  |  |  |  |  |  |  | 2 |  | 3 |  |  |  |  |  |  |
| cvw | 443 | 62 |  | 1,105 |  | 5 | 128 |  | 2 | 6 | 3 | 6 | 26 |  |  |  |  |  | 5 |  | 6 |  |  | 4 |  |  | 3 |  |  |  |  | 1 |  |  |  |  |  |  |
| cvfpu | 363 | 6 |  | 405 |  |  | 1 |  | 8 | 14 | 2 |  | 30 |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| openc910 | 1,504 | 180 | 8,427 | 2,233 | 35 | 30 | 18 | 1 | 412 | 237 | 21 | 25 | 439 |  |  | 213 | 6 |  |  | 1 | 6 | 2 |  | 9 |  | 13 |  |  |  | 2 | 2 | 2 | 2 |  |  |  |  |  |
| opene906 | 750 | 339 | 131 | 1,108 | 17 | 41 | 60 | 57 | 164 | 247 | 2 | 7 | 55 | 1 | 19 |  | 2 | 3 | 2 | 4 | 6 |  |  | 2 |  | 2 |  |  |  | 3 |  | 2 |  |  |  |  |  |  |
| boom | 85,143 | 42,311 | 3 | 2,002 | 1,881 | 993 | 189 | 167 |  | 70 | 28 | 194 | 21 | 1 |  |  |  |  | 2 |  | 6 |  |  |  |  | 1 |  |  |  |  |  |  |  |  |  |  |  |  |
| rocket-chip | 21,784 | 2,903 | 3 | 1,054 | 1,225 | 311 | 16 | 155 |  | 14 | 19 | 61 | 4 | 1 |  |  |  |  | 2 |  | 6 |  |  |  |  | 1 |  |  |  |  |  |  |  |  |  |  |  |  |
| gemmini | 36,239 | 18,251 | 3 | 1,870 | 4,582 | 1,111 | 53 | 155 |  | 36 | 20 | 192 | 6 | 1 |  |  |  |  | 2 |  | 6 |  |  |  |  | 1 | 1 |  |  |  |  |  |  |  |  |  |  |  |
| xiangshan | 19,720 | 47,096 | 23,079 | 7,815 | 4 | 4,362 | 245 |  | 36 | 246 | 72 | 330 |  |  | 3 | 18 | 31 |  |  |  | 6 | 1 |  |  |  | 1 |  |  |  |  |  |  |  |  |  |  |  |  |
| xiangshan-gen | 21,200 | 96,262 | 39,832 | 8,415 | 4 | 6,736 | 298 |  | 40 | 319 | 72 | 423 |  |  | 3 | 18 | 48 |  |  |  | 6 | 1 |  | 1 |  | 1 |  |  |  |  |  |  |  |  |  |  |  |  |
| xiangshan-lib | 59 | 19 |  | 32 |  | 3 |  |  |  |  |  |  |  |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| openpiton | 863 | 269 | 39,366 | 497 | 65 | 71 | 1,152 | 33 |  | 71 | 11 | 1 | 17 | 2 |  |  | 64 | 2 | 33 | 3 | 6 | 3 |  | 2 |  | 2 |  |  |  | 2 |  |  |  |  |  |  |  |  |
| biriscv | 161 | 5 |  | 160 |  |  | 9 |  | 9 | 7 |  |  |  |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| zipcpu | 29 | 83 |  | 155 |  | 24 |  |  | 3 | 5 |  | 10 |  |  |  |  |  |  |  |  | 6 |  |  | 13 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| hazard3 | 86 | 2 |  | 71 | 130 |  | 3 |  |  | 4 |  | 21 | 1 | 1 |  |  |  |  |  |  | 6 | 1 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| serv | 30 | 56 |  | 102 |  |  |  |  |  | 3 |  |  | 1 |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| vexriscv | 127 | 307 |  | 18 |  | 83 |  |  |  | 26 |  | 3 | 15 |  |  | 64 |  |  |  |  | 4 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| naxriscv | 455 | 1,232 |  | 90 |  | 391 |  |  |  | 180 |  | 18 | 97 |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  | 1 |  |  |  |  |  |  |  |  |
| litex | 184 | 221 |  | 24 |  | 43 |  |  |  | 26 |  | 4 | 16 |  |  |  |  |  | 2 |  | 5 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| fx68k | 32 | 111 |  | 95 |  | 9 |  |  |  | 21 |  |  | 20 |  |  |  |  |  |  |  | 6 |  |  | 20 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| pulpissimo | 492 | 32 | 149 | 466 |  | 4 | 26 |  | 48 | 6 | 1 | 4 | 2 |  |  |  | 1 | 65 | 19 |  | 6 |  |  | 2 |  |  | 3 |  |  |  | 1 |  |  |  |  |  |  |  |
| snitch | 204 |  |  | 178 | 49 |  |  |  | 28 | 6 |  | 1 | 2 | 1 |  |  |  |  | 9 |  | 6 |  |  |  |  |  | 21 |  | 4 |  | 9 |  |  |  |  |  | 1 |  |
| sonata-system | 60 | 20 |  | 113 | 14 | 11 |  |  | 6 | 6 |  | 16 |  |  | 28 |  |  |  | 3 |  | 6 | 4 |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| nvdla | 2,706 | 216 | 13,459 | 1,745 |  | 3 | 3 |  | 38 | 410 | 54 |  | 419 |  |  |  | 103 | 480 | 1 | 489 | 6 |  |  |  |  | 2 | 5 | 1 | 4 |  | 14 |  |  |  |  |  |  | 1 |
| vta | 214 | 328 |  | 255 |  | 85 |  |  |  | 3 |  |  |  |  |  |  |  |  |  |  | 6 |  |  | 12 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| tnoc | 144 | 26 |  | 201 |  | 6 | 14 |  | 20 | 1 | 24 |  |  |  |  |  |  |  | 30 |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| rggen | 622 | 4 |  | 588 |  |  |  |  | 18 |  |  |  |  |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| aib-phy | 417 | 10 | 9,451 | 441 | 13,374 | 2 | 24 | 1,440 | 17 | 4 | 40 | 6 | 5 | 1,276 | 96 |  | 423 | 1 | 8 | 10 | 6 | 265 | 149 | 1 | 126 | 55 |  | 60 | 26 |  | 6 | 3 |  |  |  |  |  |  |
| aib-protocols | 210 |  |  | 57 |  |  |  |  | 9 |  | 2 |  |  |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| axi | 16 |  |  | 18 |  |  |  |  |  |  |  |  |  |  |  |  |  |  | 2 |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| apb | 1 |  |  | 42 |  |  |  |  | 4 |  |  |  |  |  |  |  |  |  |  |  | 6 | 1 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| common-cells | 1 |  |  | 51 |  |  |  | 2 | 6 |  |  |  |  |  |  |  |  |  |  |  | 6 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| register-interface | 82 |  |  | 65 |  |  | 1 |  | 10 | 14 | 2 |  |  |  |  |  |  |  | 5 |  | 6 |  |  |  |  |  | 13 |  |  |  | 3 |  |  |  |  |  |  |  |
| verilog-ethernet | 72 | 2 |  | 101 |  |  |  |  |  | 13 | 1 | 3 |  |  |  |  |  |  |  |  | 6 |  |  |  |  |  | 2 |  |  | 2 |  |  |  |  |  |  |  |  |
| verilog-pcie | 116 |  |  | 60 |  |  |  |  |  | 45 |  |  |  |  |  |  |  | 3 |  | 3 | 6 |  |  |  |  |  | 1 |  |  |  |  |  |  |  |  |  |  |  |
| hdmi | 26 | 3 |  | 61 | 4 |  | 2 |  |  | 3 |  | 5 | 3 |  |  |  |  |  | 3 |  | 6 | 2 |  |  |  |  | 2 |  |  |  |  |  |  |  |  |  |  |  |
| wireguard-fpga | 285 | 345 | 168 | 240 | 4 | 208 | 3 | 12 | 8 | 171 |  | 2 |  |  | 8 |  | 4 |  |  |  | 6 | 12 |  | 36 |  |  | 8 |  |  |  |  |  |  |  | 2 |  |  |  |
| **total** | 213,564 | 211,836 | 151,728 | 65,001 | 28,747 | 14,608 | 7,772 | 4,709 | 2,930 | 2,787 | 1,582 | 1,485 | 1,419 | 1,317 | 1,206 | 878 | 842 | 571 | 522 | 514 | 399 | 331 | 151 | 134 | 126 | 120 | 95 | 61 | 37 | 36 | 35 | 20 | 11 | 5 | 4 | 2 | 1 | 1 |

## The recorded violations

`expected/<core>.json`: 69 files, 10.7 MB, the first 1,000 violations of each rule. A run is compared with them, and any difference fails it.

## Nightly rotation

The cores whose peak is under 10,000 MB, over 7 nights (`--plan`):

- Monday (about 14 min): earlgrey
- Tuesday (about 4 min): adams-bridge, cvfpu, cve2, core-v-mcu, hazard3, rp32-degu, verilog-pcie
- Wednesday (about 4 min): nvdla, cva6, opentitan-rv-core-ibex, veer-eh1, cv32e40x, aib-protocols, zipcpu, axi, serv, apb
- Thursday (about 4 min): earlgrey-surelog, cva6-hpdcache, veer-eh2, veerwolf, pulpissimo, ibex-tracing, rggen, vta, scr1, xiangshan-lib
- Friday (about 4 min): black-parrot-unicore, cva6-hext, cheshire, opentitan-otbn, opene906, cv32e40p, fx68k, verilog-ethernet, vexriscv, rp32-mouse
- Saturday (about 4 min): gemmini, openpiton, cva6-rv32, veer-el2, naxriscv, wireguard-fpga, biriscv, sonata-system, rp32-vfriendly, hdmi, common-cells
- Sunday (about 4 min): openc910, aib-phy, rocket-chip, snitch, cvw, cv32e40s, ibex, cv32e41p, register-interface, litex
- not on a hosted runner (recorded peak over 10,000 MB): caliptra (16 GB), pavona-egret (10 GB), pavona-dragonfly (11 GB), caliptra-ss (27 GB), black-parrot (11 GB), rsd (10 GB), boom (12 GB), xiangshan (23 GB), xiangshan-gen (35 GB), tnoc (10 GB)
