-- Level 4 (VHDL): adds its generic K.  K's own default (9) is overridden
-- by level 3, whose value comes from level 1 two levels further up.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
entity kadd is
  generic (K : natural := 9);
  port (a : in  std_logic_vector(7 downto 0);
        y : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of kadd is
begin
  y <= std_logic_vector(unsigned(a) + K);
end architecture;
