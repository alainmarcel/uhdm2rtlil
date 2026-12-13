// Level 3 (SV): parameter M (default 5) -> level 4's K = 2*M.
module smid #(parameter int M = 5) (input  logic [7:0] a,
                                    output logic [7:0] y);
  kadd #(.K(2 * M)) u_c (.a(a), .y(y));
endmodule
