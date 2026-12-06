// A function-level local written bit by bit (first write is a select) and
// returned through a part select: VeeR EL2 el2_lsu_bus_buffer f_Enc8to3
// (issue #1841).  The unwritten bits of the local read its call-entry value.
module dut #(parameter DEPTH=4) (input logic [DEPTH-1:0] a, b, output logic [2:0] y, z);
   function automatic logic [2:0] f_Enc8to3;
      input logic [7:0] Dec_value;
      logic [2:0]       Enc_value;
      Enc_value[0] = Dec_value[1] | Dec_value[3] | Dec_value[5] | Dec_value[7];
      Enc_value[1] = Dec_value[2] | Dec_value[3] | Dec_value[6] | Dec_value[7];
      Enc_value[2] = Dec_value[4] | Dec_value[5] | Dec_value[6] | Dec_value[7];
      return Enc_value[2:0];
   endfunction
   assign y = f_Enc8to3(8'(a[DEPTH-1:0]));
   assign z = f_Enc8to3(8'(b[DEPTH-1:0]));
endmodule
