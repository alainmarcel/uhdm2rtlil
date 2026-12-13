-- A VHDL package shared with SystemVerilog: a width constant and a key.
library ieee;
use ieee.std_logic_1164.all;
package cfg_pkg is
  constant DW  : natural := 6;
  constant KEY : natural := 37;
end package;
