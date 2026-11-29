// Both declarations are illegal; read_sv must report each and fail.
module illegal_decls;
  bit small;      // reserved keyword as a name (sv-tests keyword_small)
  wire x[];       // net with a dynamic dimension (ivtest net_darray_fail)
endmodule
