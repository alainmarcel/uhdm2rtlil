// An interface declared in an OUTER generate loop and handed, from an INNER
// generate block, to a child whose own port has the same name.  Surelog binds
// such an actual to the child's port copy, so the reader resolves it by name --
// and must find the instance of THIS loop iteration, not of the first one
// (tnoc_router: `g_input_block[4].g_local.u_connector` was wired to
// `g_input_block[0].receiver_if`).
interface cfg_if ();
  typedef logic [7:0] data_t;
endinterface

interface bus_if #(parameter int W = 8, parameter bit LOCAL = 1) (cfg_if types);
  logic [7:0] data;
  logic       valid;
  modport receiver (input data, valid);
  modport sender   (output data, valid);
endinterface

module connector (bus_if.receiver receiver_if, bus_if.sender sender_if);
  always_comb begin
    sender_if.data  = receiver_if.data;
    sender_if.valid = receiver_if.valid;
  end
endmodule

module mid (
  input  logic [2:0][7:0] i_data,
  input  logic [2:0]      i_valid,
  output logic [2:0][7:0] o_data,
  output logic [2:0]      o_valid
);
  cfg_if types ();
  function automatic bit is_local(int n);
    return n == 2;
  endfunction
  for (genvar i = 0; i < 3; ++i) begin : g_in
    localparam bit L = is_local(i);
    bus_if #(.W(8), .LOCAL(L)) src_if (types);
    bus_if #(.W(8), .LOCAL(L)) receiver_if (types);
    assign src_if.data  = i_data[i];
    assign src_if.valid = i_valid[i];
    if (i == 0) begin : g_first
      connector u_connector (src_if, receiver_if);
    end
    else begin : g_other
      connector u_connector (src_if, receiver_if);
    end
    assign o_data[i]  = receiver_if.data;
    assign o_valid[i] = receiver_if.valid;
  end
endmodule

module dut (
  input  logic [2:0][7:0] i_data,
  input  logic [2:0]      i_valid,
  output logic [2:0][7:0] o_data,
  output logic [2:0]      o_valid
);
  mid u_mid (.*);
endmodule
