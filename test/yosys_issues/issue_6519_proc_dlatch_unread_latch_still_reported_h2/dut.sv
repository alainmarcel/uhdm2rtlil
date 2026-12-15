// YosysHQ/yosys#6519 (closed): proc_dlatch: unread latch still reported after #6443 (always_comb processes; temporary assigned in two branches)
// https://github.com/YosysHQ/yosys/issues/6519
// Code block(s) from the issue (variant h2); harvested by test/yosys_issues/harvest.py

// ---- b0.sv
module top(input logic v0, v1, b0, b1, input logic [3:0] a, output logic [3:0] y);
logic [1:0] t;
always @* begin
    y = '0;
    if (v0)
        if (b0) begin t = a[1:0]; y = 4'(t); end
    if (v1)
        if (b1) begin t = a[3:2]; y = y + 4'(t); end
end
endmodule

