// MikePopoloski/slang#2122: a function called in a generate block before its declaration
module ADDER #( parameter int OPTION = 1 )( input [7:0] a, b, output [7:0] s);
   generate if (OPTION == 1)
      SUB sub( .sum( add(a,b)), .o(s) );
   endgenerate
   function automatic [7:0] add( input [7:0] x,y );
      add = x + y;
   endfunction
endmodule
module SUB (input [7:0] sum, output [7:0] o);
  assign o = sum;
endmodule
