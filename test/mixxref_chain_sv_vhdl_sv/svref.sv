// The SV leaf: a W-bit adder with carry out.
module add_sv #(parameter int W = 4)
               (input  logic [W-1:0] a, b,
                output logic [W-1:0] s,
                output logic         co);
  assign {co, s} = a + b;
endmodule

module ref_top (input  logic [6:0] a, b,
                output logic [6:0] s,
                output logic       co);
  add_sv #(.W(7)) u_s (.a(a), .b(b), .s(s), .co(co));
endmodule
