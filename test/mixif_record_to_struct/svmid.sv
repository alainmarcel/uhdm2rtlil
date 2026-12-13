// An SV module whose input is a packed STRUCT; it unpacks it into the core.
typedef struct packed {
  logic [1:0] op;
  logic [7:0] a;
  logic [7:0] b;
} req_t;

module st_mid (input req_t r, output logic [7:0] y);
  alu_sv u (.op(r.op), .a(r.a), .b(r.b), .y(y));
endmodule
