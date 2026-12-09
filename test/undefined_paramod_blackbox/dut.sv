// An instance of a module the sources never define, WITH parameter
// overrides, must stay a black-box cell of the bare type carrying the
// overrides -- not a `$paramod\dut::hub\...` stub whose 1-bit ports make
// `hierarchy` cut every connection to bit 0 (caliptra-ss: three 32-bit
// ahb_hrdata buses from a missing usb2 hub module read [31:1] undriven).
// `.r_o(r_o)` comes FIRST and names its signal like its port: it is a named
// connection, not a positional one, and must reach the model's 4th port.
module sink (input logic [31:0] d, output logic [31:0] q);
  assign q = d ^ 32'h0F0F_0F0F;
endmodule

module dut (input logic [31:0] a, input logic [7:0] b,
            output logic [31:0] q, output logic [7:0] r_o);
  logic [31:0] hr;
  sink u_s (.d(hr), .q(q));
  hub #(.P(3), .W(8)) u_bb (.r_o(r_o), .a_i(a), .b_i(b), .hrdata(hr));
endmodule
