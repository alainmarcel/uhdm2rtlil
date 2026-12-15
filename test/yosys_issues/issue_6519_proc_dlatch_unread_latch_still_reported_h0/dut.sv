// YosysHQ/yosys#6519 (closed): proc_dlatch: unread latch still reported after #6443 (always_comb processes; temporary assigned in two branches)
// https://github.com/YosysHQ/yosys/issues/6519
// Code block(s) from the issue (variant h0); harvested by test/yosys_issues/harvest.py

// ---- b0.sv
module top(input logic en, input logic [3:0] a, output logic [2:0] cnt);
integer i;
always_comb begin
    cnt = 0;
    if (en)
        for (i = 0; i < 4; i = i + 1)
            if (a[i]) cnt = cnt + 1;
end
endmodule

