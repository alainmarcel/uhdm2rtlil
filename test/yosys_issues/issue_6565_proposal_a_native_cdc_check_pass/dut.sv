// YosysHQ/yosys#6565 (closed): Proposal: a native CDC check pass (check_cdc), after Bedrock cdc_snitch
// https://github.com/YosysHQ/yosys/issues/6565
// Code block(s) from the issue; harvested by test/yosys_issues/harvest.py

// ---- c0.sv
   module srst (input logic clk_a, clk_b, rst_b, d, output logic y);
     logic a_q, m1;
     always_ff @(posedge clk_a) a_q <= d;
     always_ff @(posedge clk_b)
       if (rst_b) {y, m1} <= '0; else {y, m1} <= {m1, a_q};
   endmodule

// ---- c1.sv
   module rdc (input logic clk_a, clk_b, rst_a_n, rst_b_n, d, output logic y);
     logic a_q, m1, m2, p;
     always_ff @(posedge clk_a or negedge rst_a_n)
       if (!rst_a_n) a_q <= 0; else a_q <= d;
     always_ff @(posedge clk_b) begin m1 <= a_q; m2 <= m1; p <= m2; end
     always_ff @(posedge clk_b or negedge rst_b_n)
       if (!rst_b_n) y <= 0; else y <= p;
   endmodule

// ---- c2.sv
   module one (input logic clk_a, clk_b, d, output logic y);
     logic a_q;
     (* ASYNC_REG = "TRUE" *) logic m1;
     always_ff @(posedge clk_a) a_q <= d;
     always_ff @(posedge clk_b) begin m1 <= a_q; y <= ~m1; end
   endmodule

