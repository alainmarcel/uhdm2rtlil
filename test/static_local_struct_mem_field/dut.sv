// A static block-local unpacked array of packed structs is a memory; its
// field write `mem[waddr].d1 = wdat` and field read `mem[raddr].f` were not
// imported (#2090: "Could not resolve struct member access").  The same array
// at module level becomes per-element wires and always worked.
module dut(input clk, input wen, input wsel, input [3:0] raddr, waddr,
           input [7:0] wdat, input [2:0] wflag,
           output logic [7:0] rdat, output logic [2:0] rflag);
  typedef struct packed { logic [7:0] d1; logic [2:0] f; } memdat;
  always @(posedge clk) begin : p
    static memdat mem [0:15];
    rdat <= mem[raddr].d1;
    rflag <= mem[raddr].f;
    if (wen) begin
      if (wsel) mem[waddr].d1 = wdat;
      else      mem[waddr].f  = wflag;
    end
  end
endmodule
