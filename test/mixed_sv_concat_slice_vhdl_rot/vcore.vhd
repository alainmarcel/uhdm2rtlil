-- The VHDL core: rotate left of a 16-bit word (amount always in range) by a 4-bit amount.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity rot_core is
  port (x   : in  std_logic_vector(15 downto 0);
        amt : in  std_logic_vector(3 downto 0);
        y   : out std_logic_vector(15 downto 0));
end entity;

architecture rtl of rot_core is
begin
  y <= std_logic_vector(rotate_left(unsigned(x), to_integer(unsigned(amt))));
end architecture;
