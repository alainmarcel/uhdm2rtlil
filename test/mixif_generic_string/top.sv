// An SV string parameter overrides a VHDL STRING generic.
module mixif_generic_string (input  logic [7:0] a, b,
                             output logic [7:0] y);
  localparam string OP = "SUB";
  str_core #(.MODE(OP)) u (.a(a), .b(b), .y(y));
endmodule
