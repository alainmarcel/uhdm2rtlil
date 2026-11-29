// An initial block whose loop ACCUMULATES into array elements
// (`hist[i % 4] = hist[i % 4] + 1`, and the `+=` form).  The loop writes
// only bit-selects, so the import classified it as a memory-init loop and
// took the sync path, which unrolls the body into hardware reading each
// element's CURRENT value: every element became a combinational self-loop
// (`hist[0] = hist[0] + 1`) and y, derived from them, lost its value.  A
// read-modify-write of the written array is an accumulation only the
// compile-time interpreter can evaluate.  (ivtest br_gh661a's histogram.)
module initial_array_accumulate_loop(output reg [31:0] y, output reg [31:0] z);
  integer hist[3:0];
  integer acc[1:0];
  integer i;
  initial begin
    for (i = 0; i < 4; i++) hist[i] = 0;
    for (i = 0; i < 8; i = i + 1)
      hist[i % 4] = hist[i % 4] + 1;
    y = hist[0] + hist[3];          // 2 + 2
    for (i = 0; i < 2; i++) acc[i] = 10;
    for (i = 0; i < 6; i = i + 1)
      acc[i % 2] += i;
    z = acc[0] * 100 + acc[1];      // (10+0+2+4)*100 + (10+1+3+5) = 1619
  end
endmodule
