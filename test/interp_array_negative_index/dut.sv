// An initial-block interpreter write to a NEGATIVE element index.  The
// interpreter keeps an array as a std::vector indexed by the raw element
// index and grew it with `size() <= (size_t)index`: for index -1 the cast
// made it look in range, so the write landed 8 bytes BEFORE the vector and
// corrupted the heap (ivtest br_gh661a, where an unhandled $urandom_range
// evaluates to -1: `free(): invalid pointer`).  An out-of-range write is
// ignored (LRM 7.4.6).  test_memcheck.ys runs this under valgrind.
module interp_array_negative_index(output reg [31:0] y);
  integer hist[3:0];
  initial begin
    for (int i = 0; i < 4; i++) hist[i] = 0;
    // index -1, 0, 1, 2, 3, -1, 0, 1, 2, 3
    for (int i = 0; i < 10; i++) hist[(i % 5) - 1] = hist[(i % 5) - 1] + 1;
    y = hist[0] + hist[3];
  end
endmodule
