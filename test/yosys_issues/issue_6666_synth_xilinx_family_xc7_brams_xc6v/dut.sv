// YosysHQ/yosys#6666 (open): `synth_xilinx -family xc7`: `brams_xc6v_map.v` connects 64-bit `DI_A`/`DO_A` and 8-bit `DIP_A`/`DOP_A` to 32-bit/4-bit `RAMB36E1` ports
// https://github.com/YosysHQ/yosys/issues/6666
// Code block(s) from the issue; harvested by test/yosys_issues/harvest.py

// ---- b0.sv
module bram_repro(
    input logic clk, we,
    input logic [11:0] wa, ra,
    input logic [31:0] wd,
    output logic [31:0] rd
);
    logic [31:0] mem [0:4095];
    always_ff @(posedge clk) begin
        if (we) mem[wa] <= wd;
        rd <= mem[ra];
    end
endmodule

