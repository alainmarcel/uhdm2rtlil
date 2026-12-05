// Surelog#2100: '{default: V} on a ROW of a packed array of ENUM elements
// (a struct member) fills each 2-bit enum element with V, not every bit.
// read_uhdm filled 2'b11 for PARALLEL (= 1).
package pack;
  typedef enum logic [1:0] { DISABLED, PARALLEL } unit_type_t;
  typedef unit_type_t [0:4][0:1] fmt_unit_types_t;
  typedef struct packed { fmt_unit_types_t UnitTypes; } implementation_t;
  localparam implementation_t DEFAULT_NOREGS = '{
    UnitTypes:  '{'{default: PARALLEL}, '{default: DISABLED}, '{default: DISABLED},
                  '{default: DISABLED}, '{default: PARALLEL}} };
endpackage

module dut(input logic [2:0] i, input logic j,
           output logic [1:0] c41, output logic [1:0] c10, output logic [1:0] c01,
           output logic [1:0] dyn, output logic [19:0] all);
  import pack::*;
  localparam implementation_t P = DEFAULT_NOREGS;
  assign c41 = P.UnitTypes[4][1];
  assign c10 = P.UnitTypes[1][0];
  assign c01 = P.UnitTypes[0][1];
  assign dyn = P.UnitTypes[i][j];
  assign all = P.UnitTypes;
endmodule
