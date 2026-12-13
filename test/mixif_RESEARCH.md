# Mixed-language (SV <-> VHDL) binding: research summary for the `mixif_*` tests

No standard defines how an SV module binds to a VHDL entity. Neither IEEE 1800
nor IEEE 1076 covers it, so every rule here is one vendor's choice, and the
vendors disagree. Each `mixif_*` test therefore picks the majority behaviour
(Questa / Xcelium / VCS) and says so in its header. Every test source was
written from scratch for this suite. No code was copied from the sources below.

## Sources

* Siemens ModelSim SE User's Manual (v10.4), ch. 9 "Mixed-Language Simulation".
  It has the most complete public mapping tables (types, generics, values,
  `-mixedsvvh` for sharing packages, records and enums). Questa uses the same
  engine.
* AMD Vivado UG900 (simulation) and UG901 (synthesis):
  * https://docs.amd.com/r/en-US/ug900-vivado-logic-simulation/Port-Mapping-and-Supported-Port-Types
  * https://docs.amd.com/r/en-US/ug900-vivado-logic-simulation/Generics-Parameters-Mapping
  * https://docs.amd.com/r/2025.2-English/ug900-vivado-logic-simulation/VHDL-and-Verilog-Values-Mapping
  * https://docs.amd.com/r/en-US/ug900-vivado-logic-simulation/Restrictions-on-Mixed-Language-in-Simulation
  * https://docs.amd.com/r/en-US/ug901-vivado-synthesis/Instantiating-Verilog-in-VHDL
* Intel Quartus, mixed-language notes:
  https://resources.altera.com/quartushelp/24.3/hdl/vlog/vlog_file_mixed_lang.htm
* GHDL synthesis and its mixed-language status:
  * https://ghdl.github.io/ghdl/using/Synthesis.html
  * https://github.com/ghdl/ghdl-yosys-plugin/issues/136 (a Verilog parent
    cannot set a VHDL generic)
  * T. Gingold, FSiC 2023 slides: https://wiki.f-si.org/images/c/c2/Ghdl-multi-lang-slides.pdf
* nvc manual (experimental Verilog / mixed support): https://www.nickg.me.uk/nvc/manual.html
* Cadence and Synopsys behaviour is documented only in public forum threads:
  * https://verificationacademy.com/forums/t/vhdl-record-to-systemverilog-struct/29613
  * https://community.cadence.com/cadence_technology_forums/f/functional-verification/31207/connecting-vhdl-port-to-system-verilog-interface-definition-in-uvm
* Real-world mixed designs:
  * NEORV32, Verilog modules behind VHDL components, with VHDL boolean generics
    driving Verilog 0/1 parameters (BSD-3-Clause):
    https://github.com/stnolting/neorv32/tree/main/rtl/verilog
  * cocotb mixed_language example (BSD-3-Clause):
    https://github.com/cocotb/cocotb/tree/master/examples/mixed_language
  * Surelog's own tests VhdlMixed and VhdlInstantiatesSv (Apache-2.0).

## Constructs, tool rules and the tests

| construct | tool rules (summary) | tests |
|---|---|---|
| SV interface / modport port seen from VHDL | No tool binds one. The standard workaround is an SV shim with flat ports that instantiates the interface. No tool maps VHDL-2019 mode views to modports. | `iface_flat_shim`, `modport_flat_shim`, `iface_param_shim`, `iface_array_shim`, `iface_param_to_generic`; direct forms `iface_direct_view`, `iface_direct_record` |
| struct <-> record | Questa: needs `-mixedsvvh` and a shared package; fields bind by position. Vivado: whole records forbidden, fields as actuals allowed. | `struct_to_record`, `record_to_struct`, `nested_struct_record`, `unpacked_struct_record`, `vhdl_record_type_in_sv` |
| packed / unpacked arrays <-> arrays of slv, 2-D arrays | Questa / Xcelium bind by position (left to left). Quartus binds a range-direction mismatch by index. | `packed2d_to_vhdl_aoa`, `unpacked_to_vhdl_array`, `array_dir_positional`, `vhdl_2d_array`, `vhdl_aoa_to_sv_unpacked`, `vhdl_aoa_to_sv_packed2d` |
| enum <-> enumeration | Questa: int-based enums in a shared package only. Vivado and GHDL reject them. Portable form: decode to a vector. | `enum_sv_to_vhdl`, `enum_vhdl_to_sv`, `enum_pos_attr` |
| parameters <-> generics | Vivado: integer, real, string, boolean only. Questa: also std_logic_vector and time, but no `parameter type`. | `generic_integer`, `generic_boolean`, `generic_string`, `generic_slv`, `generic_real`, `generic_time`, `generic_default`, `vhdl_boolean_to_sv_bit`, `vhdl_string_to_sv`, `vhdl_slv_to_sv_param`, `vhdl_real_to_sv`, `component_generic_default`; workarounds `type_param_shim`, `struct_param_shim` |
| unconstrained VHDL ports | The width comes from the SV actual. | `unconstrained_ports` |
| signedness | Bits cross unchanged; each side applies its own declared type. | `signed_sv_to_vhdl`, `signed_vhdl_to_sv`, `integer_port`, `natural_range_port` |
| std_logic / logic / bit / boolean, 9 -> 4 states | U, X, W, - map to X; L / H map to 0 / 1; Z stays Z. Boolean maps to a 0 / 1 bit. | `bit_ports`, `boolean_port`, `std_ulogic_ports`, `sv_bit_port`, `weak_values_to_sv` |
| inout / tri; open ports; named vs positional | Vivado rejects `buffer` / `linkage`. An open VHDL input takes its default. | `inout_sv_tristate`, `inout_vhdl_tristate`, `open_port_default`, `positional_sv_to_vhdl`, `partial_assoc_to_sv`, `component_port_order` |
| case and escaped / extended identifiers | VHDL to SV: names match ignoring case when unique; an extended identifier keeps its case. | `case_sv_module`, `extended_id_sv_module`, `reserved_word_ports`, `case_vhdl_entity` |
| packages shared across languages | Questa `-mixedsvvh` only; the portable form mirrors constants. | `vhdl_pkg_in_sv`, `sv_pkg_in_vhdl`, `pkg_mirror` |
| configurations, `bind` | A configuration binding an SV module: Questa. `bind` onto a VHDL entity: Questa only. | `config_binds_sv`, `sv_bind_vhdl` |
| generate around the other language, hierarchical references, real ports | Cross-language hierarchical references are tool-specific (Questa SignalSpy, VHDL-2008 external names). Real ports are simulation-only. | `sv_gen_vhdl_inst`, `vhdl_gen_sv_inst`, `hier_ref_sv_into_vhdl`, `vhdl_external_name_sv`, `sv_real_port` |

## Oracles

* SV wrapper around a VHDL core: GHDL's synthesis of the core (`# ghdl:`).
  When GHDL cannot override a generic from the command line (real, time), a
  small VHDL reference wrapper (`vref.vhd`) is used instead.
* VHDL wrapper around an SV core: read_slang of the SV side, using `-G` for
  parameter values.
* Real port: `sat -prove` on values.

Every test is proved in `test_structural.ys`. Failing proofs are listed, with
their evidence, in `structural_expected_fail.txt`.
