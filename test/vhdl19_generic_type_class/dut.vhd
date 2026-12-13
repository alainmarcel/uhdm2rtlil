-- VHDL-2019 generic type classes: `type T is (<>)` (a discrete type) used
-- with 'succ / 'high / 'low / 'pos / 'val, instantiated over an
-- enumeration and over an integer range.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity wrap_inc is
  generic (type T is (<>));
  port (x : in T; y : out T);
end entity;
architecture rtl of wrap_inc is
begin
  y <= T'low when x = T'high else T'succ(x);
end architecture;

library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
entity vhdl19_generic_type_class is
  port (a : in  std_logic_vector(2 downto 0);
        b : in  std_logic_vector(2 downto 0);
        y : out std_logic_vector(2 downto 0);
        z : out std_logic_vector(2 downto 0));
end entity;
architecture rtl of vhdl19_generic_type_class is
  type color_t is (red, green, blue, cyan, black);
  subtype small_t is integer range 0 to 6;
  signal ca, cy : color_t;
  signal ia, iy : small_t;
begin
  ca <= color_t'val(to_integer(unsigned(a)) mod 5);
  ia <= to_integer(unsigned(b)) mod 7;
  u0 : entity work.wrap_inc generic map (T => color_t) port map (ca, cy);
  u1 : entity work.wrap_inc generic map (T => small_t) port map (ia, iy);
  y <= std_logic_vector(to_unsigned(color_t'pos(cy), 3));
  z <= std_logic_vector(to_unsigned(iy, 3));
end architecture;
