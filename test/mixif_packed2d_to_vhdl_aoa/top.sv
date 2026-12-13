// A packed 2-D SystemVerilog vector [3:0][7:0] drives a VHDL array
// (3 downto 0) of std_logic_vector(7 downto 0): element i maps to element i.
module mixif_packed2d_to_vhdl_aoa (
   input  logic [1:0] sel,
   input  logic [7:0] d0, d1, d2, d3,
   output logic [7:0] y, z);
  logic [3:0][7:0] d;
  assign d = {d3, d2, d1, d0};
  aoa_mid u (.sel(sel), .d(d), .y(y), .z(z));
endmodule
