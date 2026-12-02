// `output reg [31:0] x = 1, y = 2` in a CHILD module initializes the output
// variables (LRM 23.2.2.4: only an input port has a default value).  An
// unconnected instance got x's initializer as its output connection
// ("Output port ... is connected to constants"), the child's x and y read X,
// and the continuation port y lost its `= 2` altogether (Icarus ivtest
// module_output_port_list_def).
module M(output reg [31:0] x = 1, y = 2);
endmodule

module dut(output [31:0] px, py);
  M i_open ();                 // unconnected: no constant on its outputs
  M i_conn (.x(px), .y(py));
endmodule
