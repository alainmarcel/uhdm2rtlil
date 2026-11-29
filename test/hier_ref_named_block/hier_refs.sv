module other;
  integer v;
endmodule

module hier_refs;
  event ev;
  initial begin : b
    reg x;
  end
  initial begin : o
    begin : n
      reg k;
    end
  end
  always @(sub.i) sub.j = sub.i;
  initial begin : sub
    integer i;
    integer j;
  end
  initial begin
    hier_refs.b.x = 1'b0;
    hier_refs.o.n.k = 1'b1;
    other.v = 1;
    -> hier_refs.ev;
  end
endmodule
