// SV core: population count and parity of a 12-bit word.
module popcnt_core (input  logic [11:0] v,
                    output logic [3:0]  cnt,
                    output logic        par);
  always_comb begin
    cnt = '0;
    for (int i = 0; i < 12; i++) cnt = cnt + 4'(v[i]);
    par = ^v;
  end
endmodule
