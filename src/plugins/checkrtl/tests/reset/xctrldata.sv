// xctrl in a design that resets its control registers and not its data
// registers (issue 1916).
module xctrldata (input  logic clk, rst, in_vld,
                  input  logic [7:0] a, b, input logic [1:0] op,
                  output logic [7:0] res, acc, output logic res_vld,
                  output logic [1:0] st, lvl, mode, tp);
  logic [7:0] a_q, b_q;   // operands: data, no reset
  logic [1:0] op_q;       // operation: data, no reset
  logic       vld_q;      // control: reset
  always_ff @(posedge clk) if (in_vld) begin a_q <= a; b_q <= b; op_q <= op; end
  always_ff @(posedge clk) if (rst) vld_q <= 1'b0; else vld_q <= in_vld;
  // data into data: `res` has no reset, the X stays in data
  always_ff @(posedge clk)
    if (vld_q)
      case (op_q)
        2'd0: res <= a_q + b_q;
        2'd1: res <= a_q - b_q;
        default: res <= a_q & b_q;
      endcase
  always_ff @(posedge clk) if (rst) res_vld <= 1'b0; else res_vld <= vld_q;
  // a reset register that captures operands: they do not decide
  always_ff @(posedge clk) if (rst) acc <= '0; else acc <= acc + a_q;
  // a reset state decided by `op_q` under the reset `vld_q`: qualified
  always_ff @(posedge clk)
    if (rst) st <= '0;
    else if (vld_q) st <= op_q[0] ? 2'd1 : 2'd2;
  // a reset state decided by `sel_q` with no such enable: reported
  logic sel_q;
  always_ff @(posedge clk) sel_q <= a[0];
  always_ff @(posedge clk)
    if (rst) lvl <= '0;
    else if (sel_q) lvl <= 2'd1; else lvl <= 2'd2;
  // the same, the register declared as data in the RTL
  (* checkrtl_data *) logic cfg_q;
  always_ff @(posedge clk) cfg_q <= a[1];
  always_ff @(posedge clk)
    if (rst) mode <= '0;
    else mode <= cfg_q ? 2'd1 : 2'd2;
  // the same again, declared with -data
  logic tap_q;
  always_ff @(posedge clk) tap_q <= a[2];
  always_ff @(posedge clk)
    if (rst) tp <= '0;
    else tp <= tap_q ? 2'd1 : 2'd2;
endmodule
