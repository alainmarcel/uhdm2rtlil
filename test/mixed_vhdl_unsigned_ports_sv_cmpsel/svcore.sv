// SV core: signed compare-and-select with a clamp at a limit.
module clamp_core (input  logic [7:0] x, lim,
                   output logic [7:0] y,
                   output logic       clipped);
  assign clipped = $signed(x) > $signed(lim);
  assign y       = clipped ? lim : x;
endmodule
