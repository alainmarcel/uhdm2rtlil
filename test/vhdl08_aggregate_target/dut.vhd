-- VHDL-2008 aggregates as assignment TARGETS: a signal aggregate target
-- and a variable aggregate target split a vector into pieces.
library ieee;
use ieee.std_logic_1164.all;

entity vhdl08_aggregate_target is
  port (d   : in  std_logic_vector(5 downto 0);
        hi  : out std_logic_vector(2 downto 0);
        lo  : out std_logic_vector(1 downto 0);
        top : out std_logic;
        x   : out std_logic_vector(3 downto 0));
end entity;

architecture rtl of vhdl08_aggregate_target is
begin
  (top, hi, lo) <= d;
  process (all)
    variable p : std_logic_vector(1 downto 0);
    variable q : std_logic_vector(1 downto 0);
  begin
    (p, q) := d(3 downto 0) xor d(5 downto 2);
    x <= q & p;
  end process;
end architecture;
