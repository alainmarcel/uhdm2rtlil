// A $display with a REAL-number conversion (`%f`, `%0.2f`, `%e`, `%g`):
// Yosys's $print formatter has none, and Fmt::parse_verilog aborted the
// whole read with "unrecognized format character `f'" (ivtest scope5,
// br_gh1223a, verify_two_var_delays).  A display never shapes the logic,
// so that call is dropped with a warning; an ordinary $display is kept and
// the design reads.
module display_real_format_ignored(input logic [7:0] a, output logic [7:0] y);
  always_comb begin
    y = a + 8'd1;
    $display("real-ish %f %0.2f %e %g", a, a, a, a);
    $display("int %0d", y);
  end
endmodule
