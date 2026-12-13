-- VHDL core: a byte adder on plain vectors.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
entity badd_core is
  port (a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of badd_core is
begin
  y <= std_logic_vector(unsigned(a) + unsigned(b));
end architecture;
