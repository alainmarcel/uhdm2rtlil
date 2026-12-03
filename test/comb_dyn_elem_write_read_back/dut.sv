// Issue #1779: a dynamic-index element write whose RHS reads a variable that a
// LATER statement of the same block reassigns from the array (unrolled loop:
// `arr[p] = cnt` then `cnt = arr[p]` in the next iteration) read the FINAL
// value of that variable -- a combinational loop (verilog-pcie
// pcie_tlp_fifo_mux seg_count_cyc).
module dut #(parameter PORTS = 2) (input wire [1:0] start, input wire [3:0] sel_i, input wire [3:0] en, output reg [2:0] total);
  reg [2:0] cnt_cyc;
  reg [2:0] port_cnt_cyc [0:PORTS-1];
  reg [0:0] port_cyc;
  integer port, seg;
  always @* begin
    cnt_cyc = 0;
    port_cyc = 0;
    for (port = 0; port < PORTS; port = port + 1) port_cnt_cyc[port] = start[port];
    for (seg = 0; seg < 4; seg = seg + 1) begin
      if (en[seg]) begin
        port_cyc = sel_i[seg];
        cnt_cyc = port_cnt_cyc[port_cyc];
      end
      cnt_cyc = cnt_cyc + 1;
      port_cnt_cyc[port_cyc] = cnt_cyc;
    end
    total = cnt_cyc;
  end
endmodule
