-- The VHDL core: unsigned minimum and maximum of two words.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity minmax_core is
  port (a, b   : in  std_logic_vector(6 downto 0);
        mn, mx : out std_logic_vector(6 downto 0));
end entity;

architecture rtl of minmax_core is
begin
  mn <= a when unsigned(a) < unsigned(b) else b;
  mx <= b when unsigned(a) < unsigned(b) else a;
end architecture;
