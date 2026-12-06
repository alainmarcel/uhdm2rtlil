// `$bits` of a struct type parameter whose member is typed by an ancestor's
// type parameter: the override `logic [TW-1:0]` is declared in `dut` and is
// sized with dut's TW (44), not the same-named TW of `cache` / `relay`
// (default 1).  CVA6 hpdcache_memctrl's `$bits(hpdcache_dir_entry_t)` folded
// to 5 instead of 48 this way and the directory SRAM lost its tag (#1866).
module memctrl #(parameter type dir_entry_t = logic) (output logic [31:0] w);
  localparam int unsigned W = $bits(dir_entry_t);
  assign w = W;
endmodule
module cache #(parameter int TW = 1, parameter type tag_t = logic) (output logic [31:0] w);
  typedef struct packed { logic valid; tag_t tag; } dir_entry_t;
  memctrl #(.dir_entry_t(dir_entry_t)) m (.w(w));
endmodule
module relay #(parameter int TW = 1, parameter type tag_t = logic) (output logic [31:0] w);
  cache #(.tag_t(tag_t)) c (.w(w));
endmodule
module dut (output logic [31:0] w, output logic [31:0] w2);
  localparam int TW = 44;
  typedef logic [TW-1:0] tag_t;
  cache #(.tag_t(tag_t)) c (.w(w));
  relay #(.tag_t(tag_t)) r (.w(w2));
endmodule
