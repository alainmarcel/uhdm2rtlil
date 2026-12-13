// SV core: a 4:1 mux of bytes with an inverted-output option.
module mux4_core (input  logic [31:0] d,
                  input  logic [1:0]  sel,
                  input  logic        inv,
                  output logic [7:0]  y);
  logic [7:0] m;
  always_comb begin
    unique case (sel)
      2'd0: m = d[7:0];
      2'd1: m = d[15:8];
      2'd2: m = d[23:16];
      default: m = d[31:24];
    endcase
    y = inv ? ~m : m;
  end
endmodule
