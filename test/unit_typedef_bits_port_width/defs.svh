`ifndef DEFS_SVH
`define DEFS_SVH
typedef enum logic [1:0] {e_wr, e_rd, e_unc} op_e;
`define pkt_width(w) (w + $bits(op_e))
`define declare_widths(w) , localparam pkt_width_lp = `pkt_width(w)
`endif
