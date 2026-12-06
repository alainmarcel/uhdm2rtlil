// A `parameter type` module is named by its PORT widths; when its type binding
// changes only its INTERNALS (a local struct over the type parameter), the
// elaborated instance used to reuse the body the definition pass imported with
// the DEFAULT binding: `we`/`re` measured 5 bits instead of 48 (#1866).
module sram #(parameter int unsigned DATA_SIZE = 8) (input logic [DATA_SIZE-1:0] wdata, output logic [DATA_SIZE-1:0] rdata);
  assign rdata = wdata;
endmodule
module memctrl #(parameter type dir_entry_t = logic)
  (input dir_entry_t wentry, output dir_entry_t rentry);
  localparam int unsigned W = $bits(dir_entry_t);
  sram #(.DATA_SIZE(W)) dir_sram (.wdata(wentry), .rdata(rentry));
endmodule
module cache #(parameter type tag_t = logic)
  (input logic [47:0] w, output logic [47:0] r);
  typedef struct packed { logic valid, wback, dirty, fetch; tag_t tag; } dir_entry_t;
  dir_entry_t we, re;
  assign we = w;
  assign r = re;
  memctrl #(.dir_entry_t(dir_entry_t)) u (.wentry(we), .rentry(re));
endmodule
module dut (input logic [47:0] w, output logic [47:0] r);
  typedef logic [43:0] tag_t;
  cache #(.tag_t(tag_t)) c (.w(w), .r(r));
endmodule
