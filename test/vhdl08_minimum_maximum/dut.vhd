-- VHDL-2008 MINIMUM / MAXIMUM: on unsigned and signed (numeric_std) and on
-- integers.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl08_minimum_maximum is
  port (a : in  std_logic_vector(3 downto 0);
        b : in  std_logic_vector(3 downto 0);
        umin, umax : out std_logic_vector(3 downto 0);
        smin, smax : out std_logic_vector(3 downto 0);
        imax       : out std_logic_vector(3 downto 0));
end entity;
architecture rtl of vhdl08_minimum_maximum is
begin
  umin <= std_logic_vector(minimum(unsigned(a), unsigned(b)));
  umax <= std_logic_vector(maximum(unsigned(a), unsigned(b)));
  smin <= std_logic_vector(minimum(signed(a), signed(b)));
  smax <= std_logic_vector(maximum(signed(a), signed(b)));
  imax <= std_logic_vector(to_unsigned(maximum(to_integer(unsigned(a)) - 3,
                                               to_integer(unsigned(b)) / 2), 4))
          when to_integer(unsigned(a)) >= 3 else b;
end architecture;
