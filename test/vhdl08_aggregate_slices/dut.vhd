-- VHDL-2008 aggregates whose elements are SLICES (array-typed), mixed with
-- scalars, and a ranged choice with others.
library ieee;
use ieee.std_logic_1164.all;

entity vhdl08_aggregate_slices is
  port (a : in  std_logic_vector(2 downto 0);
        b : in  std_logic_vector(1 downto 0);
        c : in  std_logic;
        y : out std_logic_vector(5 downto 0);
        z : out std_logic_vector(5 downto 0));
end entity;

architecture rtl of vhdl08_aggregate_slices is
begin
  y <= (a, c, b);
  z <= (5 downto 4 => b(1), 1 => a(0), others => c);
end architecture;
