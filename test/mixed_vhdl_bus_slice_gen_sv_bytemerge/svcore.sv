// SV core: byte-enable merge of new data over old data, plus a changed flag.
module merge_core #(parameter int NB = 4)
  (input  logic [8*NB-1:0] old_d, new_d,
   input  logic [NB-1:0]   be,
   output logic [8*NB-1:0] q,
   output logic            chg);
  always_comb
    for (int i = 0; i < NB; i++)
      q[8*i +: 8] = be[i] ? new_d[8*i +: 8] : old_d[8*i +: 8];
  assign chg = (q != old_d);
endmodule
