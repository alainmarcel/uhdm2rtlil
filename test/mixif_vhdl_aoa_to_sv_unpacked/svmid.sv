// An SV module with an UNPACKED array port logic [7:0] d [4].
module arr_mid (input  logic [1:0] sel,
                input  logic [7:0] d [4],
                output logic [7:0] y, z);
  pick_sv u (.sel(sel), .d0(d[0]), .d1(d[1]), .d2(d[2]), .d3(d[3]),
             .y(y), .z(z));
endmodule
