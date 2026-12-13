// The SV side: an ARRAY of interface instances, one lane each, behind a
// flat-port shim; each lane is a byte adder.
interface lane_if;
  logic [7:0] a, b, s;
endinterface

module lane (lane_if l);
  assign l.s = l.a + l.b;
endmodule

module lanes_flat (input  logic [31:0] a, b,
                   output logic [31:0] s);
  lane_if bus [4] ();
  for (genvar i = 0; i < 4; i++) begin : g
    assign bus[i].a = a[8*i +: 8];
    assign bus[i].b = b[8*i +: 8];
    assign s[8*i +: 8] = bus[i].s;
    lane u (.l(bus[i]));
  end
endmodule
