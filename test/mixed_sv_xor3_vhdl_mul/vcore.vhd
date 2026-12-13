-- The VHDL core: an unsigned multiplier.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity mul_core is
  generic (W : natural := 3);
  port (a, b : in  std_logic_vector(W-1 downto 0);
        p    : out std_logic_vector(2*W-1 downto 0));
end entity;

architecture rtl of mul_core is
begin
  p <= std_logic_vector(unsigned(a) * unsigned(b));
end architecture;
