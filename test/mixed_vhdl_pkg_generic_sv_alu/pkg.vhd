-- Package constants size the wrapper's ports.
library ieee;
use ieee.std_logic_1164.all;
package alu_pkg is
  constant DATA_W : natural := 6;
  constant OP_W   : natural := 2;
  subtype word_t is std_logic_vector(DATA_W-1 downto 0);
end package;
