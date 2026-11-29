// An assignment pattern keyed by INDEX on an array of structs: `0:` / `1:`
// name elements, not members of the element struct.  Surelog matched them
// against the struct's members and rejected the read with "Undefined
// pattern key" (hdlconvertor std2017 p633's `pair_t va[int] = '{10: ...}`).
// Once read, the reader laid a keyed PARAMETER out the variable way and
// read TBL[1] as element 0; and import_param_array_elem_field took the
// INDEX for the pattern POSITION, so every DESCENDING table -- keyed or
// positional, packed or unpacked -- read the other element
// (`localparam pair_t [1:0] P = '{A, B}` has P[1] = A).
module pattern_index_key_struct_array(input logic sel,
                                      output logic [3:0] a, output logic [3:0] b,
                                      output logic [3:0] c, output logic [3:0] d,
                                      output logic [3:0] e, output logic [3:0] f);
  typedef struct packed { logic [3:0] x; logic [3:0] y; } pair_t;
  localparam pair_t TBL [2]   = '{0: '{x: 4'd1, y: 4'd2}, 1: '{x: 4'd3, y: 4'd4}};
  localparam pair_t TBD [1:0] = '{0: '{x: 4'd5, y: 4'd6}, 1: '{x: 4'd7, y: 4'd8}};
  localparam pair_t [1:0] PKD = '{'{x: 4'd9, y: 4'd10}, '{x: 4'd11, y: 4'd12}};
  localparam pair_t UPD [1:0] = '{'{x: 4'd13, y: 4'd14}, '{x: 4'd15, y: 4'd0}};
  assign e = PKD[sel].x;   // PKD[1] = 9, PKD[0] = 11
  assign f = UPD[sel].x;   // UPD[1] = 13, UPD[0] = 15
  assign a = TBL[sel].x;
  assign b = TBL[sel].y;
  assign c = TBD[sel].x;
  assign d = TBD[sel].y;
endmodule
