// Issue #1803 (cv32e40x obi_if): an interface signal declared with a
// `parameter type` bound to a struct other than the default must take the
// BOUND struct -- its width and every member the default does not have.
package p;
  typedef struct packed { logic [31:0] addr; } inst_req_t;
  typedef struct packed { logic [31:0] addr; logic we; logic [3:0] be; } data_req_t;
endpackage
interface obi_if import p::*; #(parameter type REQ_TYPE = inst_req_t);
  logic    s_req;
  REQ_TYPE req_payload;
  modport master (output s_req, req_payload);
  modport slave  (input  s_req, req_payload);
endinterface
module drv import p::*; (input logic [31:0] a, input logic w, input logic [3:0] b, obi_if.master m);
  assign m.s_req = 1'b1;
  assign m.req_payload.addr = a;
  assign m.req_payload.we = w;
  assign m.req_payload.be = b;
endmodule
module dut import p::*; (input logic [31:0] a, input logic w, input logic [3:0] b,
                         output logic we_o, output logic [3:0] be_o, output logic [31:0] addr_o);
  obi_if #(.REQ_TYPE(data_req_t)) dif();
  drv u (.a, .w, .b, .m(dif));
  assign we_o   = dif.req_payload.we;
  assign be_o   = dif.req_payload.be;
  assign addr_o = dif.req_payload.addr;
endmodule
