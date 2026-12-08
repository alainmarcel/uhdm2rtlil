// An interface instance's parameter takes its instantiation override, not the
// value of a same-named parameter of the enclosing module (Surelog elaborated
// `a_if` and `b_if` with CHANNELS = 3; tnoc_input_block's
// `tnoc_flit_if #(PACKET_CONFIG, 1) flit_if[2*CHANNELS](types)`).
// `valid` is all ones, so each count is the interface's CHANNELS.
interface bus_if #(parameter int W = 8, parameter int CHANNELS = 2) ();
  logic [CHANNELS-1:0] valid;
  logic [W-1:0]        data;
endinterface

module dut (
  input  logic       i,
  output logic [3:0] na,
  output logic [3:0] nb,
  output logic [3:0] nc
);
  localparam int CHANNELS = 3;
  bus_if #(8, 1)                a_if ();
  bus_if #(.W(8), .CHANNELS(1)) b_if ();
  bus_if                        c_if ();
  assign a_if.valid = '1;
  assign b_if.valid = '1;
  assign c_if.valid = '1;
  assign na = {3'b0, i} + a_if.valid;
  assign nb = {3'b0, i} + b_if.valid;
  assign nc = {3'b0, i} + c_if.valid;
endmodule
