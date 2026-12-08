// #1926: an assignment pattern as the actual of an UNPACKED-ARRAY port takes
// the formal's type -- `'{default: V}` fills every element.  It was imported
// as one element and zero-padded by `hierarchy` (marked uhdm_port_resized),
// so a non-zero fill reached only one element; Surelog's elaborated view even
// folds `'{default: 8'hA5}` to `8'd255`.
module arb #(parameter int N = 4, parameter int DW = 8)
  (input logic [N-1:0] req_i, input logic [DW-1:0] data_i [N], output logic [DW-1:0] data_o);
  always_comb begin
    data_o = '0;
    for (int i = 0; i < N; i++) if (req_i[i]) data_o = data_i[i];
  end
endmodule
module dut (input logic [3:0] a, output logic [7:0] o0, o1, o2, o3);
  arb u0 (.req_i(a), .data_i('{default: '0}), .data_o(o0));
  arb u1 (.req_i(a), .data_i('{default: '1}), .data_o(o1));
  arb u2 (.req_i(a), .data_i('{default: 8'hA5}), .data_o(o2));
  for (genvar g = 0; g < 1; g++) begin : G
    arb u3 (.req_i(a), .data_i('{default: 8'h3C}), .data_o(o3));
  end
endmodule
