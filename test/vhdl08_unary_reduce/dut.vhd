-- VHDL-2008 unary reduction operators and / or / xor / nand / nor / xnor
-- on a vector, and on a slice.
library ieee;
use ieee.std_logic_1164.all;

entity vhdl08_unary_reduce is
  port (v : in  std_logic_vector(5 downto 0);
        r_and, r_or, r_xor, r_nand, r_nor, r_xnor, r_slice : out std_logic);
end entity;

architecture rtl of vhdl08_unary_reduce is
begin
  r_and   <= and v;
  r_or    <= or v;
  r_xor   <= xor v;
  r_nand  <= nand v;
  r_nor   <= nor v;
  r_xnor  <= xnor v;
  r_slice <= (xor v(5 downto 3)) and (or v(2 downto 0));
end architecture;
