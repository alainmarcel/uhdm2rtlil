// A struct member select (`strb.VERIFY_RES[i]`) in a child whose PARENT
// instantiates an interface that carries a parameter named like the member
// (adams-bridge abr_reg vs abr_mem_if, #1811).  The reader bound the member
// select to that interface parameter and folded it to a constant, so the
// member was never written (a latch) and read as 444.
interface mem_if #(parameter int VERIFY_RES = 444) ();
  logic [7:0] data;
endinterface

module regs (input  logic [3:0] addr,
             input  logic       req,
             output logic [3:0] msg_o,
             output logic [3:0] res_o,
             output logic [3:0] mu_o);
  typedef struct packed {
    logic [3:0] MSG;
    logic [3:0] VERIFY_RES;
    logic [3:0] MU;
  } strb_t;
  strb_t strb;
  always_comb begin
    for (int i = 0; i < 4; i++) strb.MSG[i]        = req & (addr == 4'h0 + 4'(i));
    for (int i = 0; i < 4; i++) strb.VERIFY_RES[i] = req & (addr == 4'h4 + 4'(i));
    for (int i = 0; i < 4; i++) strb.MU[i]         = req & (addr == 4'h8 + 4'(i));
  end
  for (genvar g = 0; g < 4; g++) begin : gen_rd
    assign res_o[g] = strb.VERIFY_RES[g];
  end
  assign msg_o = strb.MSG;
  assign mu_o  = strb.MU;
endmodule

module dut (input  logic [3:0] addr,
            input  logic       req,
            output logic [3:0] msg_o,
            output logic [3:0] res_o,
            output logic [3:0] mu_o,
            output logic [7:0] d_o);
  mem_if #(.VERIFY_RES(444)) u_mem ();
  assign u_mem.data = {addr, addr};
  assign d_o = u_mem.data;
  regs u_regs (.addr, .req, .msg_o, .res_o, .mu_o);
endmodule
