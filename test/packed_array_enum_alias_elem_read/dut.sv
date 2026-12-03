// Reading ONE element of a packed array over a typedef ALIAS of an enum
// (`typedef lc_tx_e lc_tx_t;`, OpenTitan lc_ctrl_pkg): the element width was
// measured as the whole array (the element var has the array's name), so
// `synced[1]` read X as out of range (0 before #1755).  otp_ctrl
// lc_escalate_en[k], flash_phy lc_dft_en[...]: 23 warnings on Earlgrey (#1750).
package lc_pkg;
  parameter int TxWidth = 4;
  typedef enum logic [TxWidth-1:0] {On = 4'b1010, Off = 4'b0101} lc_tx_e;
  typedef lc_tx_e lc_tx_t;
endpackage
package part_pkg;
  typedef enum int {A0, A1, A2, NumAgentsIdx} agent_e;
endpackage
module sync #(parameter int NumCopies = 1) (input lc_pkg::lc_tx_t lc_en_i, output lc_pkg::lc_tx_t [NumCopies-1:0] lc_en_o);
  for (genvar j = 0; j < NumCopies; j++) assign lc_en_o[j] = lc_en_i;
endmodule
module dut import part_pkg::*; (input lc_pkg::lc_tx_t en, output lc_pkg::lc_tx_t [NumAgentsIdx+1:0] o, output lc_pkg::lc_tx_t o1);
  lc_pkg::lc_tx_t [NumAgentsIdx+1:0] synced;
  sync #(.NumCopies(NumAgentsIdx+2)) u (.lc_en_i(en), .lc_en_o(synced));
  assign o = synced;
  assign o1 = synced[1];
endmodule
