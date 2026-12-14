-- numeric_std's MAXIMUM / MINIMUM of two vectors size their result with
-- MAXIMUM(L'length, R'length), the predefined maximum of integers.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl_numeric_maximum is
  port (
    a  : in  std_logic_vector(5 downto 0);
    b  : in  std_logic_vector(3 downto 0);
    c  : in  std_logic_vector(5 downto 0);
    mx : out std_logic_vector(5 downto 0);
    mn : out std_logic_vector(5 downto 0));
end entity;

architecture rtl of vhdl_numeric_maximum is
begin
  mx <= std_logic_vector(maximum(unsigned(a), unsigned(b)));
  mn <= std_logic_vector(minimum(unsigned(a), unsigned(c)));
end architecture;
