// A case with an item for every value of its selector and no default is
// complete: no latch.  The items are unsized, so the comparison is on the
// selector extended with zeros to 32 bits.  With one item missing it is one.
module fullcase (input logic [1:0] r, output logic [3:0] full, output logic [3:0] partial);
  always_comb begin
    case (r)
      0: full = 4'h1;
      1: full = 4'h2;
      2: full = 4'h4;
      3: full = 4'h8;
    endcase
  end
  always_comb begin
    case (r)
      0: partial = 4'h1;
      1: partial = 4'h2;
      2: partial = 4'h4;
    endcase
  end
endmodule
