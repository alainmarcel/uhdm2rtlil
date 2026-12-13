-- Level 3 (VHDL): an internal signal t.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
entity vleaf is
  port (a : in  std_logic_vector(7 downto 0);
        y : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of vleaf is
  signal t : std_logic_vector(7 downto 0);
begin
  t <= a xor x"3c";
  y <= std_logic_vector(unsigned(t) + 7);
end architecture;
