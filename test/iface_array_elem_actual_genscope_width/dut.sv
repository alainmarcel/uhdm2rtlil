// A generate-scope instance whose interface actual is an ELEMENT of an
// interface array: Surelog leaves the actual unbound there, and the child's
// own copy of the port interface carries the interface's DEFAULT parameters.
// The connector instances below sit on CHANNELS = 1 interfaces while `u_wide`
// uses the default CHANNELS = 2, so the two need two modules, and the
// generate-scope one must measure `logic [CHANNELS-1:0] valid` at ONE bit
// (tnoc_route_selector's g_connector / tnoc_flit_if_connector).
interface flit_if #(parameter int W = 8, parameter int CHANNELS = 2) ();
  logic [CHANNELS-1:0] valid;
  logic [CHANNELS-1:0] ready;
  logic [W-1:0]        flit;
  modport receiver (input valid, flit, output ready);
  modport sender   (output valid, flit, input ready);
endinterface

module connector (flit_if.receiver receiver_if, flit_if.sender sender_if);
  always_comb begin
    sender_if.valid   = receiver_if.valid;
    receiver_if.ready = sender_if.ready;
    sender_if.flit    = receiver_if.flit;
  end
endmodule

module mid #(parameter int CH = 2) (
  input  logic [3:0]      i_valid,
  output logic [3:0]      o_ready,
  input  logic [3:0][7:0] i_flit,
  output logic [3:0]      o_valid,
  input  logic [3:0]      i_ready,
  output logic [3:0][7:0] o_flit,
  output logic [11:0]     o_wide
);
  flit_if #(8, 1) a_if[2*CH]();
  flit_if #(8, 1) b_if[2*CH]();
  for (genvar i = 0; i < 2; ++i) begin : g
    for (genvar j = 0; j < CH; ++j) begin : g_connector
      connector u_connector (a_if[2*j+i], b_if[CH*i+j]);
    end
  end
  flit_if #(8) c_if();
  flit_if #(8) d_if();
  connector u_wide (c_if, d_if);
  assign c_if.valid = i_valid[1:0];
  assign c_if.flit  = i_flit[0];
  assign d_if.ready = i_ready[1:0];
  assign o_wide     = {c_if.ready, d_if.valid, d_if.flit};
  for (genvar k = 0; k < 4; ++k) begin : g_io
    assign a_if[k].valid = i_valid[k];
    assign a_if[k].flit  = i_flit[k];
    assign o_ready[k]    = a_if[k].ready;
    assign o_valid[k]    = b_if[k].valid;
    assign o_flit[k]     = b_if[k].flit;
    assign b_if[k].ready = i_ready[k];
  end
endmodule

module dut (
  input  logic [3:0]      i_valid,
  output logic [3:0]      o_ready,
  input  logic [3:0][7:0] i_flit,
  output logic [3:0]      o_valid,
  input  logic [3:0]      i_ready,
  output logic [3:0][7:0] o_flit,
  output logic [11:0]     o_wide
);
  mid #(.CH(2)) u_mid (.*);
endmodule
