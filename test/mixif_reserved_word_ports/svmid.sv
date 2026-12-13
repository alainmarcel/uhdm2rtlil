// An SV module whose port names are VHDL RESERVED WORDS (in, out, bus) and
// whose name is an SV escaped identifier.
module \alu.mid (input  logic [1:0] bus,
                 input  logic [7:0] in, \out ,
                 output logic [7:0] \signal );
  alu_sv u (.op(bus), .a(in), .b(\out ), .y(\signal ));
endmodule
