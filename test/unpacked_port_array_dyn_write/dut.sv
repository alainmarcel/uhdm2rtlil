// An unpacked array that is an OUTPUT PORT, written at a dynamic index from a
// clocked block, must stay per-element registers: a $memory cannot be a
// port.  The reader made it one, re-added a wire of the port's name, and
// aborted on `count_id(id) == 0` (GHDL issue2390's `mem : out memory`).
module dut(input clk, input [1:0] a, input [7:0] d, input we, output logic [7:0] q, output logic [7:0] mem [0:3]);
  always @(posedge clk) if (we) mem[a] <= d;
  assign q = mem[a];
endmodule
