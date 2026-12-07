// A METHOD of an interface called on an element of an interface ARRAY:
// tnoc's tnoc_error_checker `else if (flit_if[1].get_tail_flit_ack(0))`.
// Surelog leaves the call's Function() null; the element exists twice in the
// elaborated model (in the interface_array's Instances(), without Task_funcs,
// and as the instance the use site's bit_select is bound to, with them), and
// the by-name lookup took the first.  Both calls imported as nothing, so
// `busy` never changed.
interface fif;
  typedef struct packed { logic head; logic tail; logic [7:0] data; } flit_t;
  logic  valid;
  logic  ready;
  flit_t flit;
  function automatic logic get_head_flit_valid(logic ch);
    return flit.head ? valid : 1'b0;
  endfunction
  function automatic logic get_tail_flit_ack(logic ch);
    return flit.tail ? (valid & ready) : 1'b0;
  endfunction
  modport sender   (output valid, input ready, output flit, import get_head_flit_valid, get_tail_flit_ack);
  modport receiver (input valid, output ready, input flit, import get_head_flit_valid, get_tail_flit_ack);
endinterface

module dut (input logic clk, input logic rst_n, input logic v, input logic h, input logic t,
            input logic [7:0] d, output logic busy, output logic [7:0] q);
  fif flit_if[2]();
  assign flit_if[1].valid = v;
  assign flit_if[1].ready = 1'b1;
  assign flit_if[1].flit  = '{head: h, tail: t, data: d};
  always_ff @(posedge clk or negedge rst_n) begin
    if (!rst_n) busy <= 1'b0;
    else if (flit_if[1].get_tail_flit_ack(0)) busy <= 1'b0;
    else if (flit_if[1].get_head_flit_valid(0)) busy <= 1'b1;
  end
  assign q = flit_if[1].flit.data;
endmodule
