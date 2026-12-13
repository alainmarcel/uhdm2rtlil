// SV core: a barrel shifter, logical left or arithmetic right.
module shift_core (input  logic [15:0] x,
                   input  logic [3:0]  n,
                   input  logic        dir,
                   output logic [15:0] y,
                   output logic        zero);
  always_comb begin
    if (dir) y = 16'($signed(x) >>> n);
    else     y = x << n;
    zero = (y == 16'h0);
  end
endmodule
