// The write request is a packed struct built in the top and taken apart in
// a submodule; the two read ports are an unpacked array of structs.
typedef struct packed { logic en; logic [1:0] addr; logic [5:0] data; } wreq_t;
typedef struct packed { logic [1:0] addr; } rreq_t;

module rf_wrap (input logic clk, input wreq_t w, input rreq_t r [2],
                output logic [5:0] d [2]);
  rf_core u (.clk(clk), .we(w.en), .wa(w.addr), .wd(w.data),
             .ra0(r[0].addr), .ra1(r[1].addr), .rd0(d[0]), .rd1(d[1]));
endmodule

module mixed_sv_struct_wr_vhdl_regfile (input logic clk, we, input logic [1:0] wa, ra0, ra1,
                                        input logic [5:0] wd, output logic [5:0] rd0, rd1);
  wreq_t w;
  rreq_t r [2];
  logic [5:0] d [2];
  assign w = '{en: we, addr: wa, data: wd};
  assign r[0].addr = ra0;
  assign r[1] = '{addr: ra1};
  rf_wrap u (.clk(clk), .w(w), .r(r), .d(d));
  assign rd0 = d[0];
  assign rd1 = d[1];
endmodule
