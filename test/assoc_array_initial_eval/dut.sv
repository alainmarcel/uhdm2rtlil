// An associative array in a testbench initial block (LRM 7.8, 7.9) is
// evaluated at read time: every $display prints the CONSTANT values a
// simulator prints (sv-tests chapter-7 associative-arrays-*).  The ordinary
// initial path printed x / '' for them.
module dut(input logic [3:0] a, output logic [3:0] y);
  int map [string];
  string words [int] = '{default: "hello"};
  string s;
  int rc;

  task show(string w[int]);
    w[1] = "d";
    $display("task %s %s", w[0], w[1]);
  endtask

  initial begin
    map["hello"] = 1;
    map["sad"] = 2;
    map["world"] = 3;
    rc = map.first(s);
    $display("%0d %0d %s", map.size, rc, s);
    rc = map.next(s);
    map.delete("hello");
    $display("%0d %s %0d", map.num, s, map.exists("hello"));
    words[0] = "a";
    show(words);
    $display("%s %s", words[0], words[1]);
  end

  assign y = a;
endmodule
