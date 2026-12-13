// A nested packed struct drives the nested VHDL record port.
typedef struct packed { logic [7:0] a; logic [7:0] b; } opnd_t;
typedef struct packed { logic [1:0] op; opnd_t opnd; } req_t;

module mixif_nested_struct_record (input  logic [1:0] op,
                                   input  logic [7:0] a, b,
                                   output logic [7:0] y);
  req_t r;
  always_comb begin
    r.op     = op;
    r.opnd.a = a;
    r.opnd.b = b;
  end
  nest_mid u (.r(r), .y(y));
endmodule
