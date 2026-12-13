// The inputs travel through a SystemVerilog interface (driven through one
// modport, read through another) before reaching the VHDL multiplexer.
interface mux_if;
  logic [5:0] d [4];
  logic [1:0] sel;
  logic [5:0] y;
  modport src (output d, output sel, input y);
  modport snk (input d, input sel, output y);
endinterface

module mux_snk (mux_if.snk m);
  mux4_core u (.d0(m.d[0]), .d1(m.d[1]), .d2(m.d[2]), .d3(m.d[3]),
               .sel(m.sel), .y(m.y));
endmodule

module mixed_sv_iface_vhdl_mux (input logic [5:0] d0, d1, d2, d3,
                                input logic [1:0] sel, output logic [5:0] y);
  mux_if m ();
  assign m.d[0] = d0;
  assign m.d[1] = d1;
  assign m.d[2] = d2;
  assign m.d[3] = d3;
  assign m.sel = sel;
  mux_snk u_snk (.m(m));
  assign y = m.y;
endmodule
