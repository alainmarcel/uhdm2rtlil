// A loop variable no one reads after its loops (`way`, loop_var_dead, #1742)
// shares its name with an inlined function's FORMAL.  The dead-variable
// cleanup matched wires by a `.<name>` suffix, so it also deleted the
// writes of `upd$func$...way` -- the argument binding -- and the second call
// read a stale argument (RSD DCacheArray, TreeLRU_CalcUpdatedState(way):
// 98 co-simulated cycles, read_slang clean).
localparam WB = 2;
function automatic logic [2:0] upd(logic [WB-1:0] way);
  logic [2:0] next = 0;
  int pos = 0;
  for (int i = 0; i < WB; i++) begin
    for (int j = 0; j < (1 << i); j++)
      next[pos + j] = way[WB - 1 - i];
    pos += (1 << i);
  end
  return next;
endfunction

module dut(input [3:0] w, input [1:0] we, input [5:0] o, output logic [5:0] y, output logic [3:0] e);
  logic [2:0] flat [2];
  always_comb begin
    for (int p = 0; p < 2; p++) begin
      flat[p] = upd(w[p*2 +: 2]);
      y[p*3 +: 3] = flat[p] ^ o[p*3 +: 3];
    end
    for (int way = 0; way < 2; way++)
      e[way*2 +: 2] = {2{we[way]}};
  end
endmodule
