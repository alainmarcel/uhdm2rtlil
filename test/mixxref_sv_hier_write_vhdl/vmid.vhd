-- The VHDL level has an internal signal k that nothing in VHDL drives:
-- the SV parent drives it through a hierarchical reference.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
entity vk is
  port (a : in  std_logic_vector(7 downto 0);
        y : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of vk is
  signal k : std_logic_vector(7 downto 0);
begin
  y <= std_logic_vector(unsigned(a) + unsigned(k));
end architecture;
