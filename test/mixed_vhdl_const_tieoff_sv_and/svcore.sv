// SV core: masked AND/OR reduction pair with a mask register-free path.
module mask_core (input  logic [9:0] v, m,
                  output logic [9:0] o,
                  output logic       all_set, any_set);
  assign o       = v & m;
  assign all_set = &(v | ~m);
  assign any_set = |o;
endmodule
