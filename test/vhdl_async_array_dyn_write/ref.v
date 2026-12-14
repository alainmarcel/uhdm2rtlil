// What the VHDL computes, written in SystemVerilog (GHDL's netlist of this
// design does not survive a SAT miter: it carries X defaults that the
// miter treats as free values).  Checked against ghdl -r by simulation.
module vhdl_async_array_dyn_write(input clk, reset, cen, input [3:0] d,
                                   input [1:0] a, output [3:0] q);
  logic [3:0] g [0:3];
  logic [3:0] c;
  always_ff @(posedge clk or posedge reset)
    if (reset) begin
      for (int i = 0; i < 4; i++) g[i] <= 4'h0;
      c <= 4'h0;
    end else if (cen) begin
      for (int i = 0; i < 4; i++) g[i][0] <= g[i][0] | d[i];
      case (d[3:2])
        2'b01: g[a] <= d;
        2'b10: g[a][a] <= d[0];
        2'b11: g[1][d[1:0]] <= d[1];
        default: c <= c + d;
      endcase
    end
  assign q = c ^ g[a];
endmodule
