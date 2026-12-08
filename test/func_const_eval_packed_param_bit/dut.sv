// A bit-select of a PACKED parameter inside a function folded at
// elaboration (constant arguments: a genvar).  verilog-ethernet's lfsr_mask()
// tests `if (LFSR_POLY[j])` in its Fibonacci loop; the compile-time
// evaluator handled only an UNPACKED array-literal parameter there, so every
// tap read 0 and the LFSR lost its feedback (wireguard-fpga lfsr, 298
// diverging co-sim cycles).  Typed, untyped and ascending-range parameters.
module dut #(parameter int W = 31,
             parameter logic [W-1:0] P = 31'h10000001,
             parameter Q = 8'b0010_0100,
             parameter logic [0:7] R = 8'b0100_0000)
            (output logic [31:0] o, output logic [31:0] oq, output logic [31:0] orr);
  function automatic [31:0] f(input logic [31:0] k);
    integer j; logic [31:0] acc;
    begin
      acc = 0;
      for (j = 1; j < W; j = j + 1)
        if (P[j]) acc = acc + j;
      f = acc + k;
    end
  endfunction
  function automatic [31:0] g(input logic [31:0] k);
    integer j; logic [31:0] acc;
    begin
      acc = 0;
      for (j = 0; j < 8; j = j + 1)
        if (Q[j]) acc = acc + j;
      g = acc + k;
    end
  endfunction
  function automatic [31:0] h(input logic [31:0] k);
    integer j; logic [31:0] acc;
    begin
      acc = 0;
      for (j = 0; j < 8; j = j + 1)
        if (R[j]) acc = acc + j;
      h = acc + k;
    end
  endfunction
  for (genvar n = 0; n < 2; n++) begin : gen
    logic [31:0] m, mq, mr;
    assign m  = f(n);
    assign mq = g(n);
    assign mr = h(n);
  end
  assign o   = gen[1].m;
  assign oq  = gen[1].mq;
  assign orr = gen[1].mr;
endmodule
