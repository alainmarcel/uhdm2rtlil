// An unpacked-array member sized by an interface parameter (`req_dly
// [0:CFG.HSK.DLY]`, rp32 tcb_lite_if) in a module with two interface ports on
// interfaces of DIFFERENT parameters: `man` (DLY=0) was sized from the
// interface definition's default (DLY=1) -- 16 bits for an 8-bit signal, a
// port-width mismatch at the connection (issue #1749).
package p;
  typedef struct packed { int unsigned DLY; } hsk_t;
  typedef struct packed { hsk_t HSK; } cfg_t;
endpackage
interface bus_if import p::*; #(parameter cfg_t CFG = '{HSK: '{DLY: 1}}) (input logic clk);
  logic [7:0] req;
  logic [7:0] req_dly [0:CFG.HSK.DLY];
  typedef struct packed { logic [7:0] dat; } req_t;
  req_t req_s_dly [0:CFG.HSK.DLY];   // struct element: an array_net
  assign req_s_dly[0] = '{dat: req};
  assign req_dly[0] = req;
  modport man (output req, input req_dly, input req_s_dly);
  modport sub (input req, input req_dly, input req_s_dly);
endinterface
module reg_req (bus_if.sub sub, bus_if.man man, output logic [7:0] o, output logic [7:0] o2);
  assign man.req = sub.req;
  assign o  = man.req_dly[0] + sub.req_dly[0] + 8'd3;
  assign o2 = man.req_s_dly[0].dat + sub.req_s_dly[0].dat + 8'd5;
endmodule
module dut import p::*; (input logic clk, input logic [7:0] a, output logic [7:0] o, output logic [7:0] o2);
  localparam cfg_t C1 = '{HSK: '{DLY: 1}};
  localparam cfg_t C0 = '{HSK: '{DLY: 0}};
  bus_if #(.CFG(C1)) bs (.clk(clk));
  bus_if #(.CFG(C0)) bm (.clk(clk));
  assign bs.req = a;
  reg_req u (.sub(bs), .man(bm), .o(o), .o2(o2));
endmodule
