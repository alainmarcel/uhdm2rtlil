// The operands are packed into a packed struct, carried through a
// submodule as one vector, unpacked again and fed to the VHDL comparator;
// the three flags come back as a packed struct field by field.
typedef struct packed { logic [7:0] a; logic [7:0] b; logic s; } req_t;
typedef struct packed { logic lt; logic eq; logic gt; } rsp_t;

module cmp_hold (input req_t rq, output rsp_t rs);
  cmp_core u (.a(rq.a), .b(rq.b), .sgn(rq.s), .lt(rs.lt), .eq(rs.eq), .gt(rs.gt));
endmodule

module mixed_sv_struct_pack_vhdl_cmp (input logic [7:0] a, b, input logic sgn,
                                      output logic lt, eq, gt);
  req_t rq;
  rsp_t rs;
  logic [$bits(req_t)-1:0] flat;
  assign flat = {a, b, sgn};
  assign rq = req_t'(flat);
  cmp_hold u_h (.rq(rq), .rs(rs));
  assign {lt, eq, gt} = rs;
endmodule
