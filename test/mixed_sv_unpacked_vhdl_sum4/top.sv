// The flat input is unpacked into an unpacked array, the array is rotated
// by two and rotated back, and repacked with a streaming concatenation.
module mixed_sv_unpacked_vhdl_sum4 (input logic [15:0] v, output logic [5:0] s);
  logic [3:0] e [4];
  logic [3:0] r [4];
  logic [3:0] u [4];
  always_comb begin
    for (int i = 0; i < 4; i++) e[i] = v[4*i +: 4];
    for (int i = 0; i < 4; i++) r[(i+2)%4] = e[i];
    for (int i = 0; i < 4; i++) u[i] = r[(i+2)%4];
  end
  sum4_core c (.v({u[3], u[2], u[1], u[0]}), .s(s));
endmodule
