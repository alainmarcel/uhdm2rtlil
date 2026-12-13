-- VHDL-2008 delimited comments /* ... */: over several lines, inside an
-- expression, inside a port list, and hiding code that must not be read.
library ieee;
use ieee.std_logic_1164.all;

entity vhdl08_block_comment is
  port (a : in  std_logic_vector(3 downto 0); /* the first operand */
        b : in  std_logic_vector(3 downto 0);
        /* c : in std_logic_vector(3 downto 0); -- removed port */
        y : out std_logic_vector(3 downto 0));
end entity;
architecture rtl of vhdl08_block_comment is
begin
  /*
  y <= a and b;
  */
  y <= a /* xor b */ or /* not */ b; /* y <= (others => '0'); */
end architecture;
