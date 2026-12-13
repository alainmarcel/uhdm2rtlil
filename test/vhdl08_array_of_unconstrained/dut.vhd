-- VHDL-2008 array whose ELEMENT is unconstrained, constrained in the
-- signal declaration (arr_t(0 to 3)(1 downto 0)); elements are indexed by
-- an input.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl08_array_of_unconstrained is
  port (d   : in  std_logic_vector(3 downto 0);
        sel : in  std_logic_vector(1 downto 0);
        y   : out std_logic_vector(1 downto 0));
end entity;

architecture rtl of vhdl08_array_of_unconstrained is
  type arr_t is array (natural range <>) of std_logic_vector;
  signal m : arr_t(0 to 3)(1 downto 0);
begin
  m(0) <= d(1 downto 0);
  m(1) <= d(3 downto 2);
  m(2) <= d(0) & d(3);
  m(3) <= not d(2 downto 1);
  y <= m(to_integer(unsigned(sel)));
end architecture;
