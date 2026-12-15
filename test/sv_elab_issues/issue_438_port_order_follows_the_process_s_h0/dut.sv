// povik/sv-elab#438 (open): Port order follows the process's name interning order, not the declaration
// https://github.com/povik/sv-elab/issues/438
// Code block(s) from the issue (variant h0); harvested by test/sv_elab_issues/harvest.py

// ---- b0.sv
module child(input zz_in, output yy_out);
	assign yy_out = zz_in;
endmodule

