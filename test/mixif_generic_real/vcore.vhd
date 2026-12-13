-- VHDL core: scale by a constant derived from a REAL generic (GAIN * 4,
-- rounded to an integer).
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
entity gain_core is
  generic (GAIN : real := 1.0);
  port (a : in  std_logic_vector(7 downto 0);
        y : out std_logic_vector(11 downto 0));
end entity;
architecture rtl of gain_core is
  constant K : natural := integer(GAIN * 4.0);
begin
  y <= std_logic_vector(resize(unsigned(a) * to_unsigned(K, 4), 12));
end architecture;
