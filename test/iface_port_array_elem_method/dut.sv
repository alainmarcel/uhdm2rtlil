// A METHOD of an interface called on an element of an interface-PORT array,
// indexed by a genvar -- tnoc's tnoc_vc_arbiter:
//   for (genvar i ...) always_comb vc_request[i] = flit_vc_if[i].get_head_flit_valid(0);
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

module arb #(parameter int N = 2) (fif.receiver rx_if[N], output logic [N-1:0] req, output logic [N-1:0] fre);
  for (genvar i = 0; i < N; ++i) begin : g
    always_comb begin
      req[i] = rx_if[i].get_head_flit_valid(0);
      fre[i] = rx_if[i].get_tail_flit_ack(0);
    end
  end
endmodule

module dut (input logic [1:0] v, input logic [1:0] r, input logic [1:0] h, input logic [1:0] t,
            input logic [15:0] d, output logic [1:0] req, output logic [1:0] fre);
  fif in_if[2]();
  for (genvar j = 0; j < 2; ++j) begin : gi
    assign in_if[j].valid = v[j];
    assign in_if[j].ready = r[j];
    assign in_if[j].flit  = '{head: h[j], tail: t[j], data: d[8*j+:8]};
  end
  arb #(.N(2)) u_arb (.rx_if(in_if), .req(req), .fre(fre));
endmodule
