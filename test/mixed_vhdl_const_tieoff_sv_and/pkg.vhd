-- The scramble key both sides of the boundary cancel with.
library ieee;
use ieee.std_logic_1164.all;
package key_pkg is
  constant KEY : std_logic_vector(9 downto 0) := "1011001110";
end package;
