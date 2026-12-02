// A module with an interface port is elaborated from what is connected to
// it.  Two instances with the same parameters of their own but interfaces of
// different parameters are two different modules: here the width of `s.d`
// and the value of `s.W` differ.  Importing the definition once gave the
// second instance the ports and the constants of the first (rp32 SoC:
// tcb_lite_lib_demultiplexer on a DLY=1 bus and on a DLY=0 bus).
interface bus_if #(parameter int W = 4);
  logic [W-1:0] d;
  modport sub (input d);
endinterface

module consumer (bus_if.sub s, output logic [15:0] y);
  // all the bits of the bus, and its width
  assign y = {8'(s.W), 8'(s.d)};
endmodule

module dut (input logic [3:0] a, input logic [7:0] b,
            output logic [15:0] ya, output logic [15:0] yb);
  bus_if #(.W(4)) bus_a ();
  bus_if #(.W(8)) bus_b ();
  assign bus_a.d = a;
  assign bus_b.d = b;
  consumer u_a (.s(bus_a), .y(ya));
  consumer u_b (.s(bus_b), .y(yb));
endmodule
