// MikePopoloski/slang#410 (closed): "Undeclared identifier"-Error for implict loop variable
// https://github.com/MikePopoloski/slang/issues/410
// Code block(s) from the issue; harvested by test/slang_issues/harvest.py

// ---- b0.sv
module m #(
    int  N,
    int	 VEC[N]
)();
    always_comb begin
        foreach(VEC[i]) begin
            automatic int v = VEC[i];
            $display(i);
        end
    end
endmodule

