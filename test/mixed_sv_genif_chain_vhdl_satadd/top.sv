// An if / else-if / else generate chain on a width computed by a constant
// function; only the middle arm is ever taken, at W = 8.
module mixed_sv_genif_chain_vhdl_satadd #(parameter int W = 8)
  (input logic [W-1:0] a, b, output logic [W-1:0] y, output logic sat);
  function automatic int half(int x); return x / 2; endfunction
  localparam int H = half(W);
  if (H > 8) begin : g_wide
    sat_core #(.W(16)) u (.a(16'(a)), .b(16'(b)), .y(), .sat());
    assign y = '0; assign sat = 1'b0;
  end else if (H == 4) begin : g_eight
    sat_core #(.W(2*H)) u (.a(a), .b(b), .y(y), .sat(sat));
  end else begin : g_other
    assign y = a | b; assign sat = 1'b0;
  end
endmodule
