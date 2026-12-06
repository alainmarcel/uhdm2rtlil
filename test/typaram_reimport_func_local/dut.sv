// A `parameter type` module imported from its definition and then re-imported
// from its elaborated instance (#1866 / #1868): the discarded body's wires must
// not outlive it in the importer's caches.  Here the function's block-local
// `t` is queued for the end-of-read undriven-local pass; the re-import freed
// it and that pass dereferenced the freed wire (OpenTitan Earlgrey, #1870).
module cache #(parameter type tag_t = logic)
  (input logic [47:0] w, input logic sel, output logic [47:0] r);
  typedef struct packed { logic valid, wback, dirty, fetch; tag_t tag; } dir_entry_t;
  function automatic dir_entry_t pick(input dir_entry_t a, input logic s);
    dir_entry_t res;
    begin
      dir_entry_t t;
      if (s) t = a;
      else   t = '0;
      res = t;
    end
    return res;
  endfunction
  dir_entry_t we, re;
  assign we = w;
  assign re = pick(we, sel);
  assign r = re;
endmodule
module dut (input logic [47:0] w, input logic sel, output logic [47:0] r);
  typedef logic [43:0] tag_t;
  cache #(.tag_t(tag_t)) c (.w(w), .sel(sel), .r(r));
endmodule
