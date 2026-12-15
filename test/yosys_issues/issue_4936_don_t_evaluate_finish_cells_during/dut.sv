// YosysHQ/yosys#4936 (open): Don't evaluate $finish cells during read_verilog
// https://github.com/YosysHQ/yosys/issues/4936
// Code block(s) from the issue; harvested by test/yosys_issues/harvest.py

// ---- c0.sv
module \$assert (A, EN);

input A, EN;

`ifndef SIMLIB_NOCHECKS
always @* begin
	if (A !== 1'b1 && EN === 1'b1) begin
		$display("Assertion %m failed!");
		$stop;
	end
end
`endif

endmodule

