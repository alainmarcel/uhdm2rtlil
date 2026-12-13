// SV core: the operation is named by a STRING parameter.
module str_sv #(parameter string MODE = "ADD")
               (input  logic [7:0] a, b,
                output logic [7:0] y);
  if (MODE == "SUB") begin : g_sub
    assign y = a - b;
  end else if (MODE == "XOR") begin : g_xor
    assign y = a ^ b;
  end else begin : g_add
    assign y = a + b;
  end
endmodule
