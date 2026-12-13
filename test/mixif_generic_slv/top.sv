// An SV logic [7:0] parameter overrides a VHDL std_logic_vector generic.
module mixif_generic_slv (input  logic [7:0] a, b,
                          output logic [7:0] y);
  localparam logic [7:0] K = 8'hA5;
  key_core #(.KEY(K)) u (.a(a), .b(b), .y(y));
endmodule
