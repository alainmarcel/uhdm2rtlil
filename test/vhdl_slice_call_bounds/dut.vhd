-- A slice whose bounds are a function call plus constants,
-- v(to_integer(i)*4 + 3 downto to_integer(i)*4): a 4-bit window at a
-- variable offset.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl_slice_call_bounds is
  port (
    i : in  std_logic_vector(1 downto 0);
    j : in  std_logic_vector(2 downto 0);
    v : in  std_logic_vector(15 downto 0);
    w : in  std_logic_vector(23 downto 0);
    y : out std_logic_vector(3 downto 0);
    z : out std_logic_vector(2 downto 0));
end entity;

architecture rtl of vhdl_slice_call_bounds is
begin
  y <= v(to_integer(unsigned(i)) * 4 + 3 downto to_integer(unsigned(i)) * 4);
  z <= w(to_integer(unsigned(j)) * 3 + 2 downto to_integer(unsigned(j)) * 3);
end architecture;
