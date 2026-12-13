// An UNPACKED struct drives a VHDL record port.  Questa maps a VHDL record
// to an unpacked SV struct (-mixedsvvh); the fields go by position.
typedef struct {
  logic [1:0] op;
  logic [7:0] a;
  logic [7:0] b;
} req_t;

module mixif_unpacked_struct_record (input  logic [1:0] op,
                                     input  logic [7:0] a, b,
                                     output logic [7:0] y);
  req_t r;
  assign r.op = op;
  assign r.a  = a;
  assign r.b  = b;
  urec_mid u (.r(r), .y(y));
endmodule
