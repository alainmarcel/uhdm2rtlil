// A struct member of an interface port reached through a TYPE-PARAMETER
// member (`user_t u;`, bound to a struct with ENUM members).  A struct with an
// enum member is a struct_var, not a struct_net, and the modport member
// geometry looked only at a net's typespec: the module, imported from its
// definition, never learned the struct, so `inp.u.ba` read 1'x and the
// `outp.u.dst = ...` writes were dropped (wireguard-fpga dpe_wg_disassembler,
// `inp.tuser.bypass_all`).
package pk;
  typedef enum logic [2:0] {A0 = 3'h0, ACPU = 3'h3, A7 = 3'h7} addr_t;
  typedef struct packed { logic ba; logic bs; addr_t src; addr_t dst; } tu_t;
endpackage
interface bif #(parameter type user_t = logic) ();
  user_t u;
  modport s (input u);
  modport m (output u);
endinterface
module blk (bif.s inp, bif.m outp, output logic f);
  assign f = inp.u.ba | inp.u.bs;
  always_comb begin
    outp.u = inp.u;
    if (f) begin
      outp.u.ba  = 1'b1;
      outp.u.dst = pk::ACPU;
    end
  end
endmodule
module dut (input pk::tu_t i, output logic f, output pk::tu_t o);
  bif #(.user_t(pk::tu_t)) a ();
  bif #(.user_t(pk::tu_t)) b ();
  assign a.u = i;
  assign o = b.u;
  blk u_blk (.inp(a), .outp(b), .f(f));
endmodule
