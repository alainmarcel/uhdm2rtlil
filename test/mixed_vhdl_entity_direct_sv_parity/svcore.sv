// SV core: even parity per byte and over the whole word, plus an error
// flag against an expected parity vector.
module par_core (input  logic [23:0] d,
                 input  logic [2:0]  exp_p,
                 output logic [2:0]  p,
                 output logic        all_p,
                 output logic        err);
  for (genvar i = 0; i < 3; i++) begin : g
    assign p[i] = ^d[8*i +: 8];
  end
  assign all_p = ^p;
  assign err   = |(p ^ exp_p);
endmodule
