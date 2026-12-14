// #2055: a child's `input logic signed` ports multiply SIGNED.  The child's
// body is imported from its definition, whose nets carry no VpiSigned, so
// `a * b` was unsigned (zero-extended to 16 bits) while `a < b`, which reads
// the signed wire, was already signed.
module smac_mid (input  logic signed [7:0]  a, b, c,
                 output logic signed [15:0] p,
                 output logic               lt);
  logic signed [15:0] c16;
  assign c16 = c;
  assign p   = a * b + c16;
  assign lt  = a < b;
endmodule

module dut (input  logic [7:0]  a, b, c,
            output logic [15:0] p,
            output logic        lt);
  smac_mid u (.a(a), .b(b), .c(c), .p(p), .lt(lt));
endmodule
