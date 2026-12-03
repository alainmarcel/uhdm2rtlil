// povik/yosys-slang#438: ports follow the declaration order
module top(output yy_out, input zz_in);
	assign yy_out = zz_in;
endmodule
