// Declarations of two black boxes with one clock, for `checkrtl_models
// -one-clock`: the ports the tests use.
(* blackbox *)
module DSP48E1 #(parameter AREG = 1) (
    input  logic        CLK,
    input  logic        CEP,
    input  logic [29:0] A,
    input  logic [17:0] B,
    output logic [47:0] P
);
endmodule

(* blackbox *)
module chacha20poly1305_encrypt_decrypt_shared (
    input  logic         clk_80p0,
    input  logic [255:0] encrypt_key,
    input  logic         encrypt_m_axis_tready,
    output logic [127:0] encrypt_m_axis_tdata
);
endmodule
