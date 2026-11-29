// `disable`, `forever` and `$display` inside constant functions (ivtest
// constfunc9 / constfunc10 / constfunc13): each made the function
// unevaluable (UH0701 "Unsupported statement"), and `disable body` from
// inside a loop also had no target.  Expected: 256, 256, 6, 7.
module constfunc_disable_forever(output [31:0] p_while, p_forever,
                                 output [7:0] p_disp, p_ret);
  function [31:0] pow2_while(input [5:0] x);
    begin : body
      pow2_while = 1;
      while (1) begin : loop
        if (x == 0) disable body;
        pow2_while = 2 * pow2_while;
        x = x - 1;
        disable loop;
        pow2_while = 0;
      end
    end
  endfunction

  function [31:0] pow2_forever(input [5:0] x);
    begin : body
      pow2_forever = 1;
      forever begin : loop
        if (x == 0) disable body;
        pow2_forever = 2 * pow2_forever;
        x = x - 1;
      end
    end
  endfunction

  function [7:0] with_display(input [7:0] a);
    begin
      with_display = a + 1;
      $display("with_display = %d", with_display);
    end
  endfunction

  function [7:0] disable_self(input [7:0] a);
    begin
      disable_self = a;
      if (a > 3) disable disable_self;
      disable_self = 0;
    end
  endfunction

  localparam P_WHILE   = pow2_while(8);
  localparam P_FOREVER = pow2_forever(8);
  localparam P_DISP    = with_display(5);
  localparam P_RET     = disable_self(7);
  assign p_while   = P_WHILE;
  assign p_forever = P_FOREVER;
  assign p_disp    = P_DISP;
  assign p_ret     = P_RET;
endmodule
