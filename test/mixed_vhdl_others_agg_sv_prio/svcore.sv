// SV core: a priority arbiter granting the lowest-numbered request.
module prio_core (input  logic [6:0] req,
                  output logic [6:0] gnt,
                  output logic       any);
  assign gnt = req & (~req + 7'd1);
  assign any = |req;
endmodule
