// The SV side: a core configured by a STRUCT-TYPED parameter, and the shim
// that assembles that struct from plain integer parameters -- the
// workaround for VHDL, which cannot pass a struct to an SV parameter.
typedef struct packed {
  logic [7:0] key;
  logic       sub;
} cfg_t;

module cfg_core #(parameter cfg_t CFG = '{key: 8'h00, sub: 1'b0})
                 (input  logic [7:0] a, b,
                  output logic [7:0] y);
  assign y = CFG.sub ? (a ^ CFG.key) - b : (a ^ CFG.key) + b;
endmodule

module cfg_shim #(parameter int KEY = 0, parameter int SUB = 0)
                 (input  logic [7:0] a, b,
                  output logic [7:0] y);
  localparam cfg_t C = '{key: KEY[7:0], sub: SUB[0]};
  cfg_core #(.CFG(C)) u (.a(a), .b(b), .y(y));
endmodule
