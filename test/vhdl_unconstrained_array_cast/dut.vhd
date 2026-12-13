-- A conversion to a user array type with no index constraint
-- (float_pkg's `UNRESOLVED_float is array (integer range <>) of
-- std_ulogic`) keeps the operand's width (#2031).
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

package uac is
  type ua is array (integer range <>) of std_ulogic;
end package;

library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
use work.uac.all;

entity vhdl_unconstrained_array_cast is
  port (a : in  std_logic_vector(7 downto 0);
        b : in  std_logic_vector(7 downto 0);
        o : out ua(3 downto -4));
end entity;

architecture rtl of vhdl_unconstrained_array_cast is
begin
  o <= ua(std_logic_vector(unsigned(a) + unsigned(b)));
end architecture;
