// A child's interface actual NAMED LIKE ONE OF THE CHILD'S OWN PORTS:
// `sink u_sink (receiver_if, ...)` where `receiver_if` is a generate-scope
// interface of the parent and also the name of sink's port (tnoc_router's
// `tnoc_flit_if_connector u_connector (receiver_if_local, receiver_if)`).
// Surelog bound the actual to the child's own port interface instance
// (`g_in[0].u_sink.receiver_if`), whose member wires nothing drives, so the
// connection dangled: every tnoc_router input read ready = 0.
interface tys; endinterface
interface fif #(parameter int K = 1) (tys types);
  logic       valid;
  logic       ready;
  logic [3:0] flit;
  modport sender   (output valid, input ready, output flit);
  modport receiver (input valid, output ready, input flit);
endinterface

module conn (fif.receiver receiver_if, fif.sender sender_if);
  assign sender_if.valid   = receiver_if.valid;
  assign receiver_if.ready = sender_if.ready;
  assign sender_if.flit    = receiver_if.flit;
endmodule

module sink (fif.receiver receiver_if, output logic ov, output logic [3:0] q, input logic r);
  assign ov = receiver_if.valid;
  assign q  = receiver_if.flit;
  assign receiver_if.ready = r;
endmodule

module rt #(parameter int K = 1) (tys types, fif.receiver receiver_if_local, output logic ov, output logic [3:0] q, input logic r);
  for (genvar i = 0; i < 1; ++i) begin : g_in
    fif #(.K(K)) receiver_if(types);
    if (i == 0) begin : g_local
      conn u_connector (receiver_if_local, receiver_if);
    end
    sink u_sink (receiver_if, ov, q, r);
  end
endmodule

module dut (input logic v, input logic [3:0] d, input logic r,
            output logic ov, output logic [3:0] q, output logic rdy);
  tys types_i();
  fif #(.K(2)) in_if(types_i);
  assign in_if.valid = v;
  assign in_if.flit  = d;
  assign rdy = in_if.ready;
  rt #(.K(2)) u_rt (types_i, in_if, ov, q, r);
endmodule
