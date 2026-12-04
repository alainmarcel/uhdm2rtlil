// The other structures scan design rules ask about: latches that hold data,
// tri-state enables that come from registers, pulse generators.  `tm` is the
// test mode pin.
module dftstruct (input logic clk, rst_n, en, tm, a, d, oe_i,
                  input logic [3:0] din, inout wire [3:0] pad, inout wire [3:0] pad_tm, inout wire [3:0] pad_in,
                  output logic q_lat, q_gate, q_pulse, q_clean, output logic [3:0] hold);
  // a latch that holds data
  always_latch if (en) hold = din;
  // the latch of a clock gate: not reported
  logic en_l;
  always_latch if (!clk) en_l = en | tm;
  wire gclk = clk & en_l;
  always_ff @(posedge gclk) q_gate <= d;
  always_ff @(posedge clk) q_lat <= ^hold;

  // tri-state enables: from a register; the same forced off in test mode;
  // from a pin
  logic oe_q;
  always_ff @(posedge clk or negedge rst_n) if (!rst_n) oe_q <= 1'b0; else oe_q <= oe_i;
  assign pad    = oe_q ? din : 4'bz;
  assign pad_tm = (oe_q & ~tm) ? din : 4'bz;
  assign pad_in = oe_i ? din : 4'bz;

  // a pulse generator on an asynchronous reset: `a` and its inverted,
  // delayed copy
  wire a_n1 = ~a;
  wire a_d  = ~(a_n1 & en);
  wire pulse_n = ~(a & a_d & ~tm);
  always_ff @(posedge clk or negedge pulse_n) if (!pulse_n) q_pulse <= 1'b0; else q_pulse <= d;
  always_ff @(posedge clk or negedge rst_n)   if (!rst_n)   q_clean <= 1'b0; else q_clean <= d;
endmodule
