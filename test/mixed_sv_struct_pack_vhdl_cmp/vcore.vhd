-- The VHDL core: a signed/unsigned magnitude comparator.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity cmp_core is
  port (a, b   : in  std_logic_vector(7 downto 0);
        sgn    : in  std_logic;
        lt, eq, gt : out std_logic);
end entity;

architecture rtl of cmp_core is
  signal l : boolean;
begin
  l  <= signed(a) < signed(b) when sgn = '1' else unsigned(a) < unsigned(b);
  lt <= '1' when l else '0';
  eq <= '1' when a = b else '0';
  gt <= '1' when not l and a /= b else '0';
end architecture;
