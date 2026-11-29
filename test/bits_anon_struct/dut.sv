// `$bits` of an ANONYMOUS struct / union type argument: Surelog compiled the
// type's keywords and members as expressions ("Unsupported expression",
// ivtest bits3).  It now folds: 48, 16, 40.
module bits_anon_struct(output [31:0] s, u, n);
  assign s = $bits(struct packed { int x; shortint y; });
  assign u = $bits(union packed { shortint a; logic [15:0] b; });
  assign n = $bits(struct packed { logic [7:0] t; struct packed { int i; } in; });
endmodule
