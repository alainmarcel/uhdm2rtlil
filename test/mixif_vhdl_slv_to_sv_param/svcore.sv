// SV core: whitening with a logic [7:0] parameter key.
module key_sv #(parameter logic [7:0] KEY = 8'h00)
               (input  logic [7:0] a, b,
                output logic [7:0] y);
  assign y = (a ^ KEY) + b;
endmodule
