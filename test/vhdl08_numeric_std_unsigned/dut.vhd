-- VHDL-2008 ieee.numeric_std_unsigned: arithmetic and comparison directly
-- on std_logic_vector, plus to_integer / to_slv.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std_unsigned.all;

entity vhdl08_numeric_std_unsigned is
  port (a, b : in  std_logic_vector(3 downto 0);
        sum  : out std_logic_vector(3 downto 0);
        dif  : out std_logic_vector(3 downto 0);
        prod : out std_logic_vector(7 downto 0);
        lt   : out std_logic;
        inc  : out std_logic_vector(3 downto 0));
end entity;

architecture rtl of vhdl08_numeric_std_unsigned is
begin
  sum  <= a + b;
  dif  <= a - b;
  prod <= a * b;
  lt   <= '1' when a < b else '0';
  inc  <= to_slv(to_integer(a) + 3, 4);
end architecture;
