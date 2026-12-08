// A memory initialiser behind a parameter guard (chili-chips eduBOS5's
// register file, issue #1922).  With SKIP_INIT = 0 the loop is a power-up
// init: 32 $meminit words and ONE read port.  It was imported as 33 $memrd
// (each `rf[i]` read) whose data wires a process also drove.  With
// SKIP_INIT = 1 there is no init at all.
module rf #(parameter bit SKIP_INIT = 1'b0) (
    input  logic        clk, we,
    input  logic [4:0]  ra, wa,
    input  logic [31:0] wd,
    output logic [31:0] rd
);
  logic [31:0] rf [32];
  initial begin
    if (!SKIP_INIT) begin
      for (int i = 0; i < 32; i++) begin
        rf[i] = '0;
      end
    end
  end
  assign rd = rf[ra];
  always @(posedge clk)
    if (we) rf[wa] <= wd;
endmodule

module dut (
    input  logic        clk, we,
    input  logic [4:0]  ra, wa,
    input  logic [31:0] wd,
    output logic [31:0] rd_init, rd_skip
);
  rf #(.SKIP_INIT(1'b0)) u_init (.clk, .we, .ra, .wa, .wd, .rd(rd_init));
  rf #(.SKIP_INIT(1'b1)) u_skip (.clk, .we, .ra, .wa, .wd, .rd(rd_skip));
endmodule
