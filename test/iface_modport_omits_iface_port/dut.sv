// An interface with its OWN port (`clk`) handed to children through a MODPORT
// that does not list it: the reader connected the interface's port as a
// member (`pop_o.clk`, `pop_o[0].clk`), which the child does not declare, and
// `hierarchy -check` rejected the cell (pulp hwpe_stream_intf_stream into
// hwpe_stream_fifo / hwpe_stream_fence, #1821).
interface stream_if (input logic clk);
  logic       valid;
  logic       ready;
  logic [7:0] data;
  modport source (output valid, output data, input ready);
  modport sink   (input valid, input data, output ready);
endinterface

module fifo1 (input logic clk_i, stream_if.sink push_i, stream_if.source pop_o);
  assign pop_o.valid = push_i.valid;
  assign pop_o.data  = ~push_i.data;
  assign push_i.ready = pop_o.ready;
endmodule

module fence #(parameter int unsigned N = 2)
  (input logic clk_i, stream_if.sink push_i [N-1:0], stream_if.source pop_o [N-1:0]);
  for (genvar i = 0; i < N; i++) begin : g
    assign pop_o[i].valid = push_i[i].valid;
    assign pop_o[i].data  = push_i[i].data ^ 8'(i);
    assign push_i[i].ready = pop_o[i].ready;
  end
endmodule

module dut #(parameter bit DEC = 1)
  (input logic clk, input logic [1:0] v, input logic [15:0] d, input logic [1:0] r,
   output logic [1:0] vo, output logic [15:0] dout, output logic [1:0] ro,
   output logic fv, output logic [7:0] fd);
  stream_if a [1:0] (.clk(clk));
  stream_if b [1:0] (.clk(clk));
  stream_if s (.clk(clk));
  stream_if t (.clk(clk));
  for (genvar i = 0; i < 2; i++) begin : io
    assign a[i].valid = v[i];
    assign a[i].data  = d[8*i +: 8];
    assign b[i].ready = r[i];
    assign vo[i] = b[i].valid;
    assign dout[8*i +: 8] = b[i].data;
    assign ro[i] = a[i].ready;
  end
  assign s.valid = v[0];
  assign s.data  = d[7:0];
  assign t.ready = r[0];
  assign fv = t.valid;
  assign fd = t.data;
  if (DEC) begin : gen_fence
    fifo1 i_fifo (.clk_i(clk), .push_i(s), .pop_o(t));
    fence #(.N(2)) i_fence (.clk_i(clk), .push_i(a), .pop_o(b));
  end
endmodule
