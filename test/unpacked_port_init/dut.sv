// The initial value of an unpacked-array OUTPUT port of the top module.
// read_uhdm gives the port a public face with element 0 at the MSB
// (reverse_unpacked_array_ports) and keeps the body's wire with element 0 at
// the LSB; the public wire's \init must be the body's, permuted the same way.
// It was copied verbatim, so the two init values contradicted each other
// through the connection and proc aborted with "Conflicting init values"
// (NvcUnit lower/concat once its run-once process became an initial).
module unpacked_port_init (
    input  logic       clk,
    input  logic [3:0] d [0:2],
    output logic [3:0] s [0:2]
);
  initial s = '{4'd4, 4'd5, 4'd6};
  always @(posedge clk) begin
    s[0] <= d[0];
    s[1] <= d[1] ^ s[0];
    s[2] <= d[2] + s[1];
  end
endmodule
