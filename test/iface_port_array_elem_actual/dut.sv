// An element of a module's own interface-PORT array as the actual of a
// child's interface port, from a generate loop -- tnoc's tnoc_input_fifo:
//   tnoc_flit_if.sender sender_if[CHANNELS]
//   for (genvar i ...) tnoc_flit_if_fifo u_fifo (..., .sender_if(sender_if[i]));
// A port is not an instance, so the element fell to a plain bit-select of the
// port's placeholder wire: g[0]'s sender_if.* floated and g[1] connected
// `\sender_if 1'x`, which `hierarchy -check` rejects ("does not have a port
// named 'sender_if'").
interface fif #(parameter int W = 8);
  logic         valid;
  logic         ready;
  logic [W-1:0] flit;
  modport sender   (output valid, input ready, output flit);
  modport receiver (input valid, output ready, input flit);
endinterface

module leaf #(parameter int W = 8, parameter int K = 0) (input logic clk, fif.receiver receiver_if, fif.sender sender_if);
  always_ff @(posedge clk) begin
    sender_if.valid <= receiver_if.valid;
    sender_if.flit  <= receiver_if.flit + W'(K);
  end
  assign receiver_if.ready = sender_if.ready;
endmodule

module mid #(parameter int W = 8, parameter int K = 0, localparam int N = 2) (input logic clk,
            fif.receiver receiver_if[N], fif.sender sender_if[N]);
  fif #(W) tmp_if[N]();
  for (genvar i = 0; i < N; ++i) begin : g
    assign tmp_if[i].valid = receiver_if[i].valid;
    assign tmp_if[i].flit  = receiver_if[i].flit;
    assign receiver_if[i].ready = tmp_if[i].ready;
    leaf #(.W(W), .K(K + i)) u_fifo (.clk(clk), .receiver_if(tmp_if[i]), .sender_if(sender_if[i]));
  end
endmodule

module dut (input logic clk, input logic [1:0] v, input logic [15:0] d, input logic [1:0] r,
            output logic [1:0] ov, output logic [15:0] q, output logic [1:0] or_);
  fif #(8) in_if[2]();
  fif #(8) out_if[2]();
  for (genvar j = 0; j < 2; ++j) begin : gi
    assign in_if[j].valid = v[j];
    assign in_if[j].flit  = d[8*j+:8];
    assign or_[j]         = in_if[j].ready;
    assign out_if[j].ready = r[j];
    assign ov[j]          = out_if[j].valid;
    assign q[8*j+:8]      = out_if[j].flit;
  end
  mid #(.W(8), .K(1)) u_mid (.clk(clk), .receiver_if(in_if), .sender_if(out_if));
endmodule
