// The SV leaf: the operation is named by a STRING parameter.
module op_sv #(parameter string OP = "ADD")
              (input  logic [7:0] a, b,
               output logic [7:0] y);
  if (OP == "SUB") begin : g_sub
    assign y = a - b;
  end else if (OP == "XOR") begin : g_xor
    assign y = a ^ b;
  end else begin : g_add
    assign y = a + b;
  end
endmodule

module ref_top (input  logic [7:0] a, b,
                output logic [7:0] y);
  op_sv #(.OP("SUB")) u_s (.a(a), .b(b), .y(y));
endmodule
