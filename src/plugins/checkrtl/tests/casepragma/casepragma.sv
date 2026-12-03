// Case pragmas that are not kept, after Cummings' "Evil Twins" papers.
// full_case on a case that is not full: synthesis sees no latch, simulation holds
module fc (input logic [1:0] sel, input logic a, b, c, output logic y);
  always @* begin
    (* full_case *) case (sel)
      2'b00: y = a;
      2'b01: y = b;
      2'b10: y = c;
    endcase
  end
endmodule
// parallel_case on overlapping items: synthesis drops the priority
module pc (input logic [2:0] irq, output logic a, b, c);
  always @* begin
    {a, b, c} = 3'b0;
    (* parallel_case *) casez (irq)
      3'b1??: a = 1'b1;
      3'b?1?: b = 1'b1;
      3'b??1: c = 1'b1;
    endcase
  end
endmodule
// SystemVerilog: unique on overlapping items, priority with no default and missing items
module uq (input logic [2:0] irq, input logic [1:0] sel, input logic p, q, output logic a, b, c, y);
  always_comb begin
    {a, b, c} = 3'b0;
    unique casez (irq)
      3'b1??: a = 1'b1;
      3'b?1?: b = 1'b1;
      3'b??1: c = 1'b1;
      default: ;
    endcase
  end
  always_comb begin
    y = 1'b0;
    priority case (sel)
      2'b00: y = p;
      2'b01: y = q;
    endcase
  end
endmodule
module casepragma (input logic clk, a, b, c, input logic [1:0] sel, input logic [2:0] irq, output logic [8:0] o);
  fc i1 (.y(o[0]), .*); pc i2 (.a(o[1]), .b(o[2]), .c(o[3]), .*);
  uq i3 (.a(o[4]), .b(o[5]), .c(o[6]), .y(o[7]), .p(a), .q(b), .*); assign o[8] = 1'b0;
endmodule
