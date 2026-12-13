// SystemVerilog core: pick one of four bytes, and its difference with the next.
module pick_sv (input  logic [1:0] sel,
                input  logic [7:0] d0, d1, d2, d3,
                output logic [7:0] y, z);
  always_comb
    case (sel)
      2'd0: begin y = d0; z = d0 - d1; end
      2'd1: begin y = d1; z = d1 - d2; end
      2'd2: begin y = d2; z = d2 - d3; end
      default: begin y = d3; z = d3 - d0; end
    endcase
endmodule
