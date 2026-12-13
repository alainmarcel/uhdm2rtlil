-- VHDL core: rotate a byte left by the generic N, then add the lane input.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
entity rotadd_core is
  generic (N : natural := 0);
  port (a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of rotadd_core is
begin
  y <= std_logic_vector(rotate_left(unsigned(a), N) + unsigned(b));
end architecture;
