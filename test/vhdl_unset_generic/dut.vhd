-- A top-level generic with no value takes its subtype's 'left, as in
-- GHDL: `positive` is 1, `natural` is 0 (#2040).
library ieee;
use ieee.std_logic_1164.all;

entity vhdl_unset_generic is
  generic (n : positive;
           m : natural);
  port (clk : in  std_logic;
        i   : in  std_logic;
        o   : out std_logic;
        a   : in  std_logic_vector(1 downto 0);
        y   : out std_logic);
end entity;

architecture rtl of vhdl_unset_generic is
  signal d : std_logic_vector(n - 1 downto 0);
begin
  (o, d) <= d & i when rising_edge(clk);
  y <= a(m) xor a(1);
end architecture;
