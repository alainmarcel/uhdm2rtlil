// read_verilog treats a module whose body is nothing but its ports as a
// black box, but any internal declaration -- including a task or function --
// makes it an ordinary module.  A port-only module that declares a task was
// marked (* blackbox *) here, so `hierarchy -auto-top` found no top at all
// (Icarus ivtest task_noop2).
module dut(a);
  input a;
  task otto;
    ;
  endtask
endmodule
