// Behavioural models of the Xilinx clocking / IO primitives wireguard-fpga
// instantiates, for the sweep (ext_ip/wireguard-fpga.json).  The ports and
// parameters are those of yosys's xilinx/cells_xtra.v (the black-box stubs
// the project's own gen_xilinx_bb.py writes), so every override binds.  The
// bodies are NOT the silicon: a PLL passes its input clock through and locks
// out of reset.  They exist so the SoC has a clock in simulation -- with
// black-box stubs every clock is undriven and the co-sim compares an inert
// design -- and all three sides (RTL, read_uhdm, read_slang) read the same
// models.  LUT1 / LUT2 / DSP48E1 stay black boxes: modelled LUTs turn the
// TRNG's ring oscillators into real combinational loops.

module PLLE2_BASE(CLKFBOUT, CLKOUT0, CLKOUT1, CLKOUT2, CLKOUT3, CLKOUT4, CLKOUT5, LOCKED, CLKFBIN, CLKIN1, PWRDWN, RST);
  parameter BANDWIDTH = "OPTIMIZED";
  parameter integer CLKFBOUT_MULT = 5;
  parameter CLKFBOUT_PHASE = "0.000";
  parameter CLKIN1_PERIOD = "0.000";
  parameter integer CLKOUT0_DIVIDE = 1;
  parameter CLKOUT0_DUTY_CYCLE = "0.500";
  parameter CLKOUT0_PHASE = "0.000";
  parameter integer CLKOUT1_DIVIDE = 1;
  parameter CLKOUT1_DUTY_CYCLE = "0.500";
  parameter CLKOUT1_PHASE = "0.000";
  parameter integer CLKOUT2_DIVIDE = 1;
  parameter CLKOUT2_DUTY_CYCLE = "0.500";
  parameter CLKOUT2_PHASE = "0.000";
  parameter integer CLKOUT3_DIVIDE = 1;
  parameter CLKOUT3_DUTY_CYCLE = "0.500";
  parameter CLKOUT3_PHASE = "0.000";
  parameter integer CLKOUT4_DIVIDE = 1;
  parameter CLKOUT4_DUTY_CYCLE = "0.500";
  parameter CLKOUT4_PHASE = "0.000";
  parameter integer CLKOUT5_DIVIDE = 1;
  parameter CLKOUT5_DUTY_CYCLE = "0.500";
  parameter CLKOUT5_PHASE = "0.000";
  parameter integer DIVCLK_DIVIDE = 1;
  parameter REF_JITTER1 = "0.010";
  parameter STARTUP_WAIT = "FALSE";
  output CLKFBOUT;
  output CLKOUT0;
  output CLKOUT1;
  output CLKOUT2;
  output CLKOUT3;
  output CLKOUT4;
  output CLKOUT5;
  output LOCKED;
  input CLKFBIN;
  input CLKIN1;
  input PWRDWN;
  input RST;
  // co-sim model: every output follows the input clock, locked out of reset
  assign CLKFBOUT = CLKIN1;
  assign CLKOUT0 = CLKIN1;
  assign CLKOUT1 = CLKIN1;
  assign CLKOUT2 = CLKIN1;
  assign CLKOUT3 = CLKIN1;
  assign CLKOUT4 = CLKIN1;
  assign CLKOUT5 = CLKIN1;
  assign LOCKED = ~RST & ~PWRDWN;
endmodule

module BUFG(
    
    output O,
    input I);

  assign O = I;
endmodule

module IBUFGDS(O, I, IB);
  parameter CAPACITANCE = "DONT_CARE";
  parameter DIFF_TERM = "FALSE";
  parameter IBUF_DELAY_VALUE = "0";
  parameter IBUF_LOW_PWR = "TRUE";
  parameter IOSTANDARD = "DEFAULT";
  output O;
  input I;
  input IB;
  assign O = I;
endmodule

module BUFGMUX_CTRL(O, I0, I1, S);
  output O;
  input I0;
  input I1;
  input S;
  assign O = S ? I1 : I0;
endmodule

module ODDR(Q, C, CE, D1, D2, R, S);
  parameter DDR_CLK_EDGE = "OPPOSITE_EDGE";
  parameter INIT = 1'b0;
  parameter [0:0] IS_C_INVERTED = 1'b0;
  parameter [0:0] IS_D1_INVERTED = 1'b0;
  parameter [0:0] IS_D2_INVERTED = 1'b0;
  parameter SRTYPE = "SYNC";
  parameter MSGON = "TRUE";
  parameter XON = "TRUE";
  output Q;
  input C;
  input CE;
  input D1;
  input D2;
  input R;
  input S;
  // co-sim model: D1 registered on the rising edge (SAME_EDGE-like)
  reg q;
  always @(posedge C)
    if (R) q <= 1'b0;
    else if (S) q <= 1'b1;
    else if (CE) q <= D1;
  assign Q = q;
endmodule

module STARTUPE2(CFGCLK, CFGMCLK, EOS, PREQ, CLK, GSR, GTS, KEYCLEARB, PACK, USRCCLKO, USRCCLKTS, USRDONEO, USRDONETS);
  parameter PROG_USR = "FALSE";
  parameter SIM_CCLK_FREQ = "0.0";
  output CFGCLK;
  output CFGMCLK;
  output EOS;
  output PREQ;
  input CLK;
  input GSR;
  input GTS;
  input KEYCLEARB;
  input PACK;
  input USRCCLKO;
  input USRCCLKTS;
  input USRDONEO;
  input USRDONETS;
  assign CFGCLK = 1'b0;
  assign CFGMCLK = 1'b0;
  assign EOS = 1'b1;
  assign PREQ = 1'b0;
endmodule
