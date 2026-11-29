// A sequential UDP's `initial q = 1'b0;` names the UDP's own `reg q`.  The
// UHDM elaborator bound `q` through the instantiating module, which has a
// wire `q`, and UhdmLint rejected the read with "Illegal lhs of type wire
// "q"" (ivtest pr298, br_ml20190806a).
primitive udp_latch(q, e, d);
  output q;
  input  e;
  input  d;
  reg    q;
  initial q = 1'b0;
  table
  // e d : q : q+
     1 1 : ? : 1 ;
     1 0 : ? : 0 ;
     0 ? : ? : - ;
  endtable
endprimitive

module udp_initial_reg_binding(input e, input d, output q);
  udp_latch u(q, e, d);
endmodule
