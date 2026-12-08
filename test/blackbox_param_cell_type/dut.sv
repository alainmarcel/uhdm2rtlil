// An instance of a module declared (* blackbox *) in the source, with a
// parameter override: wireguard-fpga's Xilinx primitive stubs (bb.sv,
// `LUT1 #(.INIT(2'b01))`).  read_uhdm typed the cell
// `$paramod\LUT1\INIT=s32'...`, a module that exists only inside the
// design, so the netlist could not be bound to the primitive's model.
// read_verilog and read_slang keep `LUT1` with INIT as a cell parameter.
(* blackbox *)
module LUT1 (output O, input I0);
  parameter [1:0] INIT = 0;
endmodule

(* blackbox *)
module LUT2 (output O, input I0, I1);
  parameter [3:0] INIT = 0;
endmodule

// String-valued defaults: the definition itself is never imported under
// its own name (PLLE2_BASE in the same bb.sv).
(* blackbox *)
module PLL (output CLKOUT0, input CLKIN1);
  parameter BANDWIDTH = "OPTIMIZED";
  parameter integer MULT = 5;
endmodule

module dut (input logic a, b, output logic y, z, w, p, v);
  LUT1 #(.INIT(2'b01)) u_inv (.O(y), .I0(a));
  LUT1 #(.INIT(2'b10)) u_buf (.O(z), .I0(a));
  LUT2 #(.INIT(4'b0111)) u_nand (.O(w), .I0(a), .I1(b));
  PLL #(.MULT(4), .BANDWIDTH("HIGH")) u_pll (.CLKOUT0(p), .CLKIN1(a));
  // an ordinary output, so the co-sim compares something (the stubs drive nothing)
  assign v = a ^ b;
endmodule
