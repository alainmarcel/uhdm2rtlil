// MikePopoloski/slang#2145: unsized literals wider than 32 bits (LRM 5.7.1)
module top(output logic [63:0] a, b, c, output logic [7:0] wa, wb, wc, output logic za);
  assign a = 'hz_0000_0000;
  assign b = 'hx3x2x1x0x;
  assign c = 'h1_0000_0000;
  assign wa = $bits('hz_0000_0000);
  assign wb = $bits('hx3x2x1x0x);
  assign wc = $bits('h1_0000_0000);
  // the upper word is z extension, not zeros (the x case is not
  // checked: Verilator is 2-state)
  assign za = (a[63:32] === 32'hzzzzzzzz);
endmodule
