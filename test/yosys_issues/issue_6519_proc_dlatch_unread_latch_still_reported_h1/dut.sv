// YosysHQ/yosys#6519 (closed): proc_dlatch: unread latch still reported after #6443 (always_comb processes; temporary assigned in two branches)
// https://github.com/YosysHQ/yosys/issues/6519
// Code block(s) from the issue (variant h1); harvested by test/yosys_issues/harvest.py

// ---- b0.sv
module top(input logic en, input logic [3:0] a, b, output logic [3:0] y);
logic [3:0] t;
always_comb begin
    y = '0;
    if (en) begin
        t = a ^ b;
        y = t + 4'd1;
    end
end
endmodule

