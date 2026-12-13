-- VHDL-2008 matching equality operators ?= and ?/= on vectors and scalars;
-- the std_ulogic results drive the outputs directly.
library ieee;
use ieee.std_logic_1164.all;

entity vhdl08_match_eq_ne is
  port (a, b : in  std_logic_vector(3 downto 0);
        eq, ne, e1, n1 : out std_logic);
end entity;

architecture rtl of vhdl08_match_eq_ne is
begin
  eq <= a ?= b;
  ne <= a ?/= b;
  e1 <= a(0) ?= b(3);
  n1 <= a(2) ?/= b(1);
end architecture;
