-- VHDL core: signed multiply-add and a signed comparison.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
entity smac_core is
  port (a, b, c : in  std_logic_vector(7 downto 0);
        p       : out std_logic_vector(15 downto 0);
        lt      : out std_logic);
end entity;
architecture rtl of smac_core is
begin
  p  <= std_logic_vector(signed(a) * signed(b) + resize(signed(c), 16));
  lt <= '1' when signed(a) < signed(b) else '0';
end architecture;
