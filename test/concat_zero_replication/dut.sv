// A ZERO-count replication inside a larger concatenation is legal and adds
// no bits (LRM 11.4.12.1): ibex_icache pads its tag to 22 bits with
// `{22-TAG_SIZE{1'b0}}`, and with TAG_SIZE = 22 every read warned "Invalid
// replication count 0" and "Empty operand in concatenation" (OpenTitan
// Earlgrey, issue #1750).  The value was always right; the warnings were not.
module dut #(parameter int TAG_SIZE = 22) (input logic [TAG_SIZE-1:0] tag, input logic [5:0] ecc,
                                            output logic [27:0] padded);
  assign padded = {ecc, {22-TAG_SIZE{1'b0}}, tag};
endmodule
