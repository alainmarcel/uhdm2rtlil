// Level 2 (SV): instantiates the VHDL leaf as u_l.
module smid (input  logic [7:0] a,
             output logic [7:0] y);
  vleaf u_l (.a(a), .y(y));
endmodule
