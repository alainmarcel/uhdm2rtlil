-- VHDL-2008 fixed_pkg: ufixed addition (full-precision result), resize with
-- truncation, and to_slv.
library ieee;
use ieee.std_logic_1164.all;
use ieee.fixed_float_types.all;
use ieee.fixed_pkg.all;

entity vhdl08_fixed_ufixed_add is
  port (a : in  std_logic_vector(3 downto 0);   -- ufixed(1 downto -2)
        b : in  std_logic_vector(3 downto 0);   -- ufixed(2 downto -1)
        s : out std_logic_vector(5 downto 0);   -- ufixed(3 downto -2)
        r : out std_logic_vector(2 downto 0));  -- ufixed(2 downto 0)
end entity;
architecture rtl of vhdl08_fixed_ufixed_add is
  signal fa : ufixed(1 downto -2);
  signal fb : ufixed(2 downto -1);
  signal fs : ufixed(3 downto -2);
begin
  fa <= to_ufixed(a, 1, -2);
  fb <= to_ufixed(b, 2, -1);
  fs <= fa + fb;
  s <= to_slv(fs);
  r <= to_slv(resize(fs, 2, 0, fixed_wrap, fixed_truncate));
end architecture;
