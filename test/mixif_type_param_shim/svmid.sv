// A module with a TYPE PARAMETER cannot be configured from VHDL (no tool
// maps a VHDL generic to an SV type parameter); a shim with flat ports
// fixes the type, and VHDL instantiates the shim.
module tp_mid #(parameter type T = logic [3:0])
               (input  logic [1:0] op,
                input  T           a, b,
                output T           y);
  alu_sv u (.op(op), .a(a), .b(b), .y(y));
endmodule

module tp_shim (input  logic [1:0] op,
                input  logic [7:0] a, b,
                output logic [7:0] y);
  tp_mid #(.T(logic [7:0])) u (.op(op), .a(a), .b(b), .y(y));
endmodule
