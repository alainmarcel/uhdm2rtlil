// A packed SystemVerilog [0:3][7:0] drives a VHDL 2-D array (0 to 3,
// 7 downto 0) of std_logic, dimension by dimension.
module mixif_vhdl_2d_array (
   input  logic [1:0] sel,
   input  logic [7:0] d0, d1, d2, d3,
   output logic [7:0] y, z);
  logic [0:3][7:0] d;
  assign d = {d0, d1, d2, d3};
  m2_mid u (.sel(sel), .d(d), .y(y), .z(z));
endmodule
