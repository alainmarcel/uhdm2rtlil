// Issue #1778 (a): a memory written with a dynamic index in a CLOCKED block
// and read only through an INSTANCE PORT actual (`.d(mem[rd_ptr])`) is
// expanded per element, and the write was assigned on the element wire itself
// -- a combinational loop on every bit, never clocked (verilog-pcie
// pcie_s10_if_tx).  Every element must be a register.
module sub (input wire [7:0] d, output wire [7:0] q);
  assign q = d;
endmodule
module dut (input wire clk, input wire [7:0] din, input wire [4:0] wr_ptr,
            input wire [4:0] rd_ptr, output wire [7:0] dout);
  reg [7:0] mem [31:0];
  always @(posedge clk) begin
    mem[wr_ptr] <= din;
  end
  sub u (.d(mem[rd_ptr]), .q(dout));
endmodule
