// MikePopoloski/slang#2164 (closed): Compat: array 2/4 state conversion
// https://github.com/MikePopoloski/slang/issues/2164
// Code block(s) from the issue; harvested by test/slang_issues/harvest.py

// ---- b0.sv
module top;
  task automatic read_counters(output logic [63:0] values[32]);
    foreach (values[i]) values[i] = '0;
  endtask

  
  bit [63:0] counters[32];
  initial read_counters(counters);
endmodule

