// An unpacked array declared DESCENDING, logic [7:0] d [3:0], drives a VHDL
// array (0 to 3).  Arrays associate by POSITION, not by index: d[3] (the
// left element) lands in VHDL element 0.  The wrapper stores the bytes
// reversed so the binding is a pass-through.  Positional binding is what
// Questa / Xcelium / VCS do (and what SV array assignment means); Quartus
// documents the opposite, binding a range-direction mismatch by index.
module mixif_array_dir_positional (
   input  logic [1:0] sel,
   input  logic [7:0] d0, d1, d2, d3,
   output logic [7:0] y, z);
  logic [7:0] d [3:0];
  assign d[3] = d0;
  assign d[2] = d1;
  assign d[1] = d2;
  assign d[0] = d3;
  aoa_mid u (.sel(sel), .d(d), .y(y), .z(z));
endmodule
