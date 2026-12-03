// Issue #1773: three always_comb blocks, each writing a loop-indexed field of a
// DIFFERENT member array of one packed struct (OpenTitan aes_core / usbdev
// hw2reg).  The loop-member bound of #1772 walked element indices past the
// end of each member into the next ones, so every block claimed its
// neighbours too: multi-driven bits and a latch (checkrtl.expected gates it;
// proc / check cannot see the duplicate hold driver).
package p;
  typedef struct packed { logic [31:0] d; logic de; } din_t;
  typedef struct packed { logic [31:0] d; } dout_t;
  typedef struct packed {
    din_t  [3:0] data_in;
    dout_t [3:0] iv;
    dout_t [3:0] data_out;
  } hw2reg_t;
endpackage
module dut (input logic we, input logic [3:0][31:0] a, b, output p::hw2reg_t hw2reg);
  always_comb begin : clr
    for (int i = 0; i < 4; i++) begin
      hw2reg.data_in[i].d  = '0;
      hw2reg.data_in[i].de = we;
    end
  end
  always_comb begin : iv_put
    for (int i = 0; i < 4; i++) hw2reg.iv[i].d = a[i];
  end
  always_comb begin : out_put
    for (int i = 0; i < 4; i++) hw2reg.data_out[i].d = b[i];
  end
endmodule
