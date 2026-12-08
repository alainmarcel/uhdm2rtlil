package p;
  parameter int BankW = 1;
  parameter int PageW = 3;
  parameter int NumSeeds = 2;
  typedef struct packed { logic [1:0] sel; logic [BankW+PageW-1:0] addr; } page_addr_t;
  parameter bit [BankW-1:0] SeedBank = 0;
  parameter bit [1:0] SeedInfoSel = 0;
  parameter bit [PageW-1:0] CreatorInfoPage = 1;
  parameter bit [PageW-1:0] OwnerInfoPage = 2;
  parameter bit [PageW-1:0] IsolatedInfoPage = 3;
  parameter page_addr_t SeedInfoPageSel [NumSeeds] = '{
    '{ sel: SeedInfoSel, addr: {SeedBank, CreatorInfoPage} },
    '{ sel: SeedInfoSel, addr: {SeedBank, OwnerInfoPage} }
  };
  parameter page_addr_t IsolatedPageSel = '{ sel: SeedInfoSel, addr: {SeedBank, IsolatedInfoPage} };
endpackage
module cfg import p::*; #(parameter logic [BankW-1:0] Bank = 0, parameter logic [1:0] InfoSel = 0)
  (input logic [7:0] i, input logic c, input logic o, input logic s, output logic [7:0] q);
  for (genvar k = 0; k < 8; k++) begin : gen_priv
    localparam logic [PageW-1:0] CurPage = k;
    localparam page_addr_t CurAddr = '{sel: InfoSel, addr: {Bank, PageW'(CurPage)}};
    if (CurAddr == SeedInfoPageSel[0]) begin : gen_creator
      assign q[k] = i[k] & c;
    end else if (CurAddr == SeedInfoPageSel[1]) begin : gen_owner
      assign q[k] = i[k] & o;
    end else if (CurAddr == IsolatedPageSel) begin : gen_iso
      assign q[k] = i[k] & s;
    end else begin : gen_normal
      assign q[k] = i[k];
    end
  end
endmodule
module dut (input logic [7:0] i, input logic c, o, s, output logic [7:0] q0, q1);
  cfg #(.Bank(0), .InfoSel(0)) u0 (.i, .c, .o, .s, .q(q0));
  cfg #(.Bank(1), .InfoSel(0)) u1 (.i, .c, .o, .s, .q(q1));
endmodule
