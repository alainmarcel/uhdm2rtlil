// Two always_comb blocks write DIFFERENT fields of the same struct array,
// each inside a for loop over the element (OpenTitan usbdev hw2reg.configin
// rdy / pend, issue #1770).  The loop-variable element made each process claim
// the whole `configin` array: two drivers on every bit and a latch per field.
// Each process must drive only the fields it writes.
package p;
  typedef struct packed { logic d; logic de; } fld_t;
  typedef struct packed { fld_t rdy; fld_t pend; } cfg_t;
  typedef struct packed { cfg_t [1:0] configin; } hw2reg_t;
endpackage
module dut (input logic [1:0] a, b, c, output p::hw2reg_t hw2reg);
  always_comb begin : m1
    for (int i = 0; i < 2; i++) begin
      hw2reg.configin[i].rdy.de = a[i];
      hw2reg.configin[i].rdy.d  = 1'b0;
    end
  end
  always_comb begin : m2
    for (int i = 0; i < 2; i++) begin
      hw2reg.configin[i].pend.de = b[i];
      hw2reg.configin[i].pend.d  = c[i];
    end
  end
endmodule
