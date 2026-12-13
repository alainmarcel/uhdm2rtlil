-- VHDL core sized and keyed from the VHDL package.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
use work.cfg_pkg.all;
entity kadd_core is
  port (a, b : in  std_logic_vector(DW - 1 downto 0);
        y    : out std_logic_vector(DW - 1 downto 0));
end entity;
architecture rtl of kadd_core is
begin
  y <= std_logic_vector(unsigned(a) + unsigned(b) + KEY);
end architecture;
