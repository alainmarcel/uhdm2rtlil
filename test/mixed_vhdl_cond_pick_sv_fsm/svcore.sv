// SV core: a small sequence-detector FSM (detects 1,0,1 on din) with an
// enum state held in a struct register, sync reset.
module seq_core (input  logic clk, rst, din,
                 output logic hit,
                 output logic [1:0] st);
  typedef enum logic [1:0] {S0, S1, S10, S101} state_t;
  typedef struct packed { state_t s; logic h; } reg_t;
  reg_t r;
  always_ff @(posedge clk)
    if (rst) r <= '0;
    else begin
      r.h <= (r.s == S10) && din;
      unique case (r.s)
        S0:   r.s <= din ? S1 : S0;
        S1:   r.s <= din ? S1 : S10;
        S10:  r.s <= din ? S101 : S0;
        default: r.s <= din ? S1 : S10;
      endcase
    end
  assign hit = r.h;
  assign st  = r.s;
endmodule
