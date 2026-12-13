// SystemVerilog declares a variable of the VHDL RECORD type itself, imported
// from the VHDL package (Questa -mixedsvvh style), and drives the VHDL
// record port with it.
import req_pkg::*;

module mixif_vhdl_record_type_in_sv (input  logic [1:0] op,
                                     input  logic [7:0] a, b,
                                     output logic [7:0] y);
  req_rec r;
  assign r.op = op;
  assign r.a  = a;
  assign r.b  = b;
  rec_mid u (.r(r), .y(y));
endmodule
