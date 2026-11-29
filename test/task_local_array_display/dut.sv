// A $display argument that reads an element of a task-local array
// (`$display("%0d", a[i])` inside the task, called from `initial`).  The
// $print argument was imported without the process's comb value map, so the
// local array (which exists only as tracked in-flight values, never as a
// module wire) was not found:
//     ERROR: Could not find wire 'a' for bit select
// ivtest pr2533175 / pr2132552 / task_mem.
module task_local_array_display(output reg [7:0] y);
  task fill;
    begin : blk
      reg [7:0] a[3:0];
      integer i;
      for (i = 0; i < 4; i = i + 1) a[i] = i * 3 + 1;
      for (i = 0; i < 4; i = i + 1)
        if (a[i] != i * 3 + 1) $display("FAILED a[%0d] = %0d", i, a[i]);
      y = a[2];
    end
  endtask
  initial fill;
endmodule
