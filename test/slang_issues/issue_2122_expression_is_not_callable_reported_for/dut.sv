// MikePopoloski/slang#2122 (closed): Expression is not callable reported for valid function call within a generate statement
// https://github.com/MikePopoloski/slang/issues/2122
// Code block(s) from the issue; harvested by test/slang_issues/harvest.py

// ---- b0.sv
module ADDER #( parameter int OPTION = 1 )( input [7:0] a, b);
   generate if (OPTION == 1)
      SUB sub( .sum( add(a,b)) );
   endgenerate
   function automatic [7:0] add( input [7:0] x,y );
      add = x + y;
   endfunction
endmodule

module SUB (input [7:0] sum);
endmodule

