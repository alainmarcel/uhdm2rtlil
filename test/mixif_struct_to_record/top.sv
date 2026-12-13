// SystemVerilog drives a VHDL RECORD port with a packed struct whose fields
// mirror the record's, in the same order (the Questa / Xcelium mapping:
// field by field, by position).
typedef struct packed {
  logic [1:0] op;
  logic [7:0] a;
  logic [7:0] b;
} req_t;

module mixif_struct_to_record (input  logic [1:0] op,
                               input  logic [7:0] a, b,
                               output logic [7:0] y);
  req_t r;
  assign r = '{op: op, a: a, b: b};
  rec_mid u (.r(r), .y(y));
endmodule
