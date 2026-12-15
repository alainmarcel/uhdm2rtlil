// povik/sv-elab#438 (open): Port order follows the process's name interning order, not the declaration
// https://github.com/povik/sv-elab/issues/438
// Code block(s) from the issue (variant h1); harvested by test/sv_elab_issues/harvest.py

// ---- b0.sv
module top(output yy_out, input zz_in);
	assign yy_out = zz_in;
endmodule

