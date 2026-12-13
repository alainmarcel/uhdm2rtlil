# Cross-module references and overrides in nested mixed-language hierarchies (`mixxref_*`)

Every `mixxref_*` test is an SV -> VHDL -> SV (or deeper) hierarchy in which a
parameter or generic is overridden from far away, or a signal is reached
across a language boundary. Almost none of this is standardised. Each test
header says which tool behaviour it follows. All sources were written from
scratch.

## Rules found (summary)

* **`defparam` onto a VHDL generic.** Tools disagree:
  * ModelSim/Questa forbid it ("The defparam statement is not allowed for
    setting generic values").
  * Vivado synthesis takes overrides only at instantiation.
  * Riviera errors.
  * Xcelium warns and *keeps the default*.
  * Quartus synthesis reportedly applies it on a directly instantiated entity.

  No tool documents a defparam *through* a VHDL level to an SV module, and
  Quartus rejects any defparam more than one level down even in pure Verilog.
  IEEE 1800 23.10.1: a defparam inside a generate scope / instance array cannot
  reach outside it.
* **Chained overrides (SV param -> VHDL generic -> SV param)** work in Questa,
  with typed truncate/pad rules. A generic left `open` falls back to its
  default. String generics cross both ways. Type generics / `parameter type`
  do not cross (Questa; Vivado allows only integer, real, string and boolean).
* **VHDL configurations** may bind a Verilog module with a generic map, but
  cannot extend into a Verilog instance (Questa). Command-line overrides
  (vsim `-G`, Xcelium `-generic`, nvc `-g`) reach any depth.
* **Hierarchical references.**
  * SV -> VHDL signals: Questa only, read-only (no assign/force; SignalSpy is
    the workaround). Vivado and Active-HDL forbid them.
  * VHDL-2008 external names: in Questa they may cross Verilog levels if they
    begin and end in VHDL.
  * `bind` onto a VHDL entity: Questa.
  * A VHDL generate label `g(2)` appears as `g[2]` in a Verilog path (Questa).
  * Verilog-to-Verilog upward references may cross VHDL levels (ModelSim).
* **The same module at two depths** with two overrides becomes two
  specialisations.

## Sources

* ModelSim User's Manual (v10.5b), "Mixed-Language Simulation". ModelSim SE
  Reference Manual, `vsim -g/-G`.
* AMD UG900, Generics/Parameters Mapping and Restrictions on Mixed Language in
  Simulation:
  https://docs.amd.com/r/en-US/ug900-vivado-logic-simulation/Generics-Parameters-Mapping
* AMD UG901, VHDL in Verilog:
  https://docs.amd.com/r/en-US/ug901-vivado-synthesis/VHDL-in-Verilog
* Intel Quartus messages 13473 / 13486 (cross-hierarchy defparam):
  https://resources.altera.com/quartushelp/21.1/msgs/msgs/evrfx2_veri_unsupported_cross_hierarchy_defparam.htm
* Accellera sv-bc mail quoting the 1364/1800 defparam rules:
  https://accellera.org/images/eda/sv-bc/9012.html
* Aldec Riviera FAQ: https://support.aldec.com/en/support/resources/documentation/faq/1108/print_page
* Verification Academy:
  * https://verificationacademy.com/forums/ovm/hierarchical-reference-vhdl-signal-sv-module
  * https://verificationacademy.com/forums/t/how-to-override-vhdl-generics-using-vopt-g-option/29669
* Cadence forum, "Verilog generics on VHDL instances":
  https://community.cadence.com/cadence_technology_forums/f/functional-verification/27464/verilog-generics-on-vhdl-instances
* nvc manual (`-g` with a dotted path): https://www.nickg.me.uk/nvc/manual.html.
  GHDL overrides only the top entity's generics.
* Public example: cocotb `examples/mixed_language` (BSD-3-Clause), with
  parameters <-> generics over two levels.

## Tests

| shape | test |
|---|---|
| defparam through VHDL onto a nested SV parameter | `defparam_sv_under_vhdl`, `defparam_two_depths` |
| defparam onto a VHDL generic (through SV / direct) | `defparam_vhdl_generic`, `defparam_vhdl_generic_direct` |
| defparam through a VHDL generate iteration `g[2]` | `defparam_vhdl_generate` |
| SV -> VHDL -> SV chain with expressions | `chain_sv_vhdl_sv` |
| default overridden two levels up (4 levels) | `default_two_levels_up` |
| `generic map (W => open)` | `generic_map_open` |
| string / type generics relayed | `string_chain`, `type_generic` |
| configuration with a generic map, nested configuration | `config_generic_map`, `config_nested` |
| SV hierarchical read through VHDL, SV write into VHDL | `sv_hier_read_deep`, `sv_hier_write_vhdl` |
| VHDL-2008 external name crossing an SV level | `vhdl_external_name_deep` |
| bind onto a VHDL entity reading an internal signal | `bind_vhdl_internal` |
| upward reference from an SV module under VHDL | `upward_ref` |
| hierarchical reference through a VHDL generate label | `gen_label_hier_ref` |
| same SV module at two depths, two overrides | `two_depths` |

Oracle: the equivalent single-language design with every override written in
place. That is `svref.sv` read by read_slang, or GHDL's synthesis with `-g` / a
`vref.vhd` wrapper. Failing proofs are listed in
`structural_expected_fail.txt`.
