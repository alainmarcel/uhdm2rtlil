// An element of an INTERFACE ARRAY as the actual of a child's interface
// port, inside a module instantiated from a GENERATE scope -- tnoc's
// tnoc_error_checker (`.sender_if(flit_if[4])`), under tnoc_input_block's
// `g_error_checker.g[i]`.  An instance in a generate scope also imports the
// module's plain DEFINITION, which has no wires for the array's members, and
// there `flit_if[1]` aborted the whole read ("Could not find wire 'flit_if'
// for bit select").  The $paramod copy, which hierarchy keeps, connects it.
interface fif #(parameter int W = 8);
  logic         valid;
  logic         ready;
  logic [W-1:0] flit;
  modport sender   (output valid, input ready, output flit);
  modport receiver (input valid, output ready, input flit);
endinterface

module pass (fif.receiver receiver_if, fif.sender sender_if);
  assign sender_if.valid   = receiver_if.valid;
  assign sender_if.flit    = receiver_if.flit;
  assign receiver_if.ready = sender_if.ready;
endmodule

module chk #(parameter int W = 8) (fif.receiver receiver_if, fif.sender sender_if);
  fif #(W) flit_if[3]();
  pass u_a (.receiver_if(receiver_if), .sender_if(flit_if[1]));
  pass u_b (.receiver_if(flit_if[1]),  .sender_if(sender_if));
endmodule

module dut (input logic [1:0] v, input logic [15:0] d, input logic [1:0] r,
            output logic [1:0] ov, output logic [15:0] q, output logic [1:0] or_);
  fif #(8) a[2]();
  fif #(8) b[2]();
  for (genvar i = 0; i < 2; ++i) begin : g
    assign a[i].valid = v[i];
    assign a[i].flit  = d[8*i+:8];
    assign or_[i]     = a[i].ready;
    assign b[i].ready = r[i];
    assign ov[i]      = b[i].valid;
    assign q[8*i+:8]  = b[i].flit;
    chk #(.W(8)) u_chk (.receiver_if(a[i]), .sender_if(b[i]));
  end
endmodule
