// A built-in gate's terminals are scalar (LRM 28.3): a WIDER expression on
// one contributes its least-significant bit.  The cell was built with the
// whole vector and the read died with "Expected port to have width 1 in
// internal cell ($_BUF_)" (ivtest gate_connect1).
module gate_terminal_vector_lsb(input logic [1:0] in, input logic [2:0] x,
                                output logic [2:0] out, output logic o_and);
  buf buf1(out[0], 1);
  buf buf2(out[1], 2'b01);
  buf buf3(out[2], in[1:0]);
  and g(o_and, x[2:1], x);   // LSBs: x[1] & x[0]
endmodule
