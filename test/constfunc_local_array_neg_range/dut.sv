// A constant function staging values in a LOCAL unpacked array whose range
// has a NEGATIVE low bound (`reg [31:0] local_array[1:-1]`).  Both
// evaluators indexed the array's storage by the raw index: Surelog left
// `array_value(-1)` unfolded (a uint64_t slot for -1), and read_uhdm's
// fallback evaluator dropped a[-1] and KEPT the out-of-range a[2] write, so
// array_value(2) returned 2 instead of X.  An out-of-range write is ignored
// and an out-of-range read returns X (LRM 7.4.6).  ivtest br_gh674.
module constfunc_local_array_neg_range(output [31:0] ym1, y0, yp1,
                                       output xm2, xp2);
  function integer array_value(input integer idx);
    reg [31:0] local_array[1:-1];
    integer i;
    begin
      for (i = -2; i <= 2; i = i + 1) local_array[i] = i * 7;
      array_value = local_array[idx];
    end
  endfunction
  localparam avm2 = array_value(-2);
  localparam avm1 = array_value(-1);
  localparam av0  = array_value(0);
  localparam avp1 = array_value(1);
  localparam avp2 = array_value(2);
  assign ym1 = avm1;
  assign y0  = av0;
  assign yp1 = avp1;
  assign xm2 = avm2 === 32'bx;
  assign xp2 = avp2 === 32'bx;
endmodule
