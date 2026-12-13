-- VHDL-2008 fixed_pkg: sfixed multiplication (full-precision product) and
-- sfixed subtraction.
library ieee;
use ieee.std_logic_1164.all;
use ieee.fixed_pkg.all;

entity vhdl08_fixed_sfixed_mult is
  port (a : in  std_logic_vector(3 downto 0);   -- sfixed(1 downto -2)
        b : in  std_logic_vector(3 downto 0);   -- sfixed(1 downto -2)
        p : out std_logic_vector(7 downto 0);   -- sfixed(3 downto -4)
        d : out std_logic_vector(4 downto 0));  -- sfixed(2 downto -2)
end entity;
architecture rtl of vhdl08_fixed_sfixed_mult is
  signal fa, fb : sfixed(1 downto -2);
begin
  fa <= to_sfixed(a, 1, -2);
  fb <= to_sfixed(b, 1, -2);
  p <= to_slv(fa * fb);
  d <= to_slv(fa - fb);
end architecture;
