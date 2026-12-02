// An initial block is a sequence of BLOCKING updates.  `bar = bar * foo`
// reads its own target, so it must be evaluated in order like `bar *= foo`;
// the sync path emitted it as a continuous `bar = bar * foo`, a
// combinational self-loop (SAT picked 0).  And the loop below uses `++foo`,
// which the compile-time interpreter did not evaluate, so the loop never
// ended and the block was dropped at the iteration budget
// (Icarus ivtest program2: foo == 10, bar == 9! == 362880).
module dut(output int of, ob, oc, od);
  int foo, bar, c, d;
  initial begin
    bar = 1;
    for (foo = 1; foo < 10; ++foo)
      bar = bar * foo;
  end
  initial begin
    c = 1;
    c = c + 2;
    c = c * 5;          // 15
  end
  initial begin
    d = 100;
    for (int i = 0; i < 4; i++)
      --d;              // 96
  end
  assign of = foo;
  assign ob = bar;
  assign oc = c;
  assign od = d;
endmodule
