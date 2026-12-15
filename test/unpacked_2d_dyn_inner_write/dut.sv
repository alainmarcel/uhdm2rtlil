// Writes into a two-dimensional unpacked array, which read_uhdm imports as
// one flat wire with per-row alias wires:
//  * `m[i][sel] = d` with a DYNAMIC index in a combinational block fell
//    through to the read path: the value went to a $shiftx temp and the
//    element kept its old value (YosysHQ/yosys#6615, where read_verilog
//    latched the other rows);
//  * `for (j) f[0][j] <= ...` in an always_ff registered the ROW aliases
//    while the writes addressed the flat wire, so the flop vanished and f
//    became combinational.
module dut (input clk, input [1:0] sel, input rsel, input [7:0] d,
            output logic [7:0] y0, y1, y2, y3, z);
    logic [7:0] m [0:1][0:3];
    logic [7:0] f [0:1][0:3];
    always @(*) begin
        for (integer i = 0; i < 2; i = i + 1)
            for (integer j = 0; j < 4; j = j + 1)
                m[i][j] = f[i][j];
        m[rsel][sel] = d;
    end
    always @(posedge clk)
        for (integer i = 0; i < 2; i = i + 1)
            for (integer j = 0; j < 4; j = j + 1)
                f[i][j] <= m[i][j];
    assign y0 = f[0][0];
    assign y1 = f[0][3];
    assign y2 = f[1][1];
    assign y3 = m[1][2];
    assign z  = f[rsel][sel];
endmodule
