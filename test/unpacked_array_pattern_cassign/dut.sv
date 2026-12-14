// #2058: a continuous assignment of an assignment pattern to a WHOLE
// unpacked net array.  The array_net's inner logic_net left a stray 1-bit
// `p` in name_map, so the whole-array path was skipped and the element
// wires were never driven.
module dut (input  logic [1:0] a, b,
            output logic [1:0] y, z);
  wire [1:0] p [0:1];
  assign p = '{a, b};
  assign y = p[0];
  assign z = p[1];
endmodule
