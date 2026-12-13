// SV core: an accumulator with clear and enable, and an overflow sticky bit.
module acc_core (input  logic       clk, clr, en,
                 input  logic [7:0] d,
                 output logic [7:0] acc,
                 output logic       ovf);
  always_ff @(posedge clk)
    if (clr) begin
      acc <= '0; ovf <= 1'b0;
    end else if (en) begin
      {ovf, acc} <= {1'b0, acc} + {1'b0, d} | {ovf, 8'h00};
    end
endmodule
