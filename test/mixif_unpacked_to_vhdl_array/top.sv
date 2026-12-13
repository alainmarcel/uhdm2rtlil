// An UNPACKED SystemVerilog array logic [7:0] d [4] (that is [0:3]) drives
// a VHDL array (0 to 3) of std_logic_vector: left element to left element.
module mixif_unpacked_to_vhdl_array (
   input  logic [1:0] sel,
   input  logic [7:0] d0, d1, d2, d3,
   output logic [7:0] y, z);
  logic [7:0] d [4];
  assign d[0] = d0;
  assign d[1] = d1;
  assign d[2] = d2;
  assign d[3] = d3;
  aoa_mid u (.sel(sel), .d(d), .y(y), .z(z));
endmodule
