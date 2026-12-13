// An SV type (logic [5:0]) is passed to a VHDL-2008 TYPE GENERIC.  No
// vendor documents this mapping (Questa explicitly does not support type
// parameters across the boundary); it is tested as the natural reading.
module mixxref_type_generic (input  logic [5:0] a, b,
                             output logic [5:0] y);
  vtyp #(.T(logic [5:0])) u_v (.a(a), .b(b), .y(y));
endmodule
