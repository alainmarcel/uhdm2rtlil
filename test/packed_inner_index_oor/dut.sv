// YosysHQ/yosys#6597: a constant index outside an inner packed dimension is invalid (LRM 7.4.5): the write does nothing, the read is X
module top (input logic clk, input logic [7:0] d, output logic [7:0] w, output logic [1:0][3:0] q, output logic r);
  logic [1:0][3:0] a;
  always_comb begin
    a = d;
    a[0][5] = 1'b1;
    a[1][7] = 1'b0;
  end
  assign w = a;
  assign r = a[0][4];
  always_ff @(posedge clk) begin
    q <= d;
    q[1][6] <= 1'b1;
  end
endmodule
