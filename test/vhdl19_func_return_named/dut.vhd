-- VHDL-2019 function return identifier: `return r of unsigned` names the
-- return subtype, which the body uses to size a local variable.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl19_func_return_named is
  port (a, b : in  std_logic_vector(3 downto 0);
        y    : out std_logic_vector(3 downto 0));
end entity;
architecture rtl of vhdl19_func_return_named is
  function addx(x, z : unsigned) return r of unsigned is
    variable t : r;
  begin
    t := x + z;
    return t xor "0101";
  end function;
  signal o : unsigned(3 downto 0);
begin
  o <= addx(unsigned(a), unsigned(b));
  y <= std_logic_vector(o);
end architecture;
