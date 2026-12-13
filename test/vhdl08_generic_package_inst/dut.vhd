-- VHDL-2008 generic package and package instantiation: one generic package
-- instantiated twice (`package p is new gp generic map (...)`) with different
-- widths and offsets.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

package gp is
  generic (W : natural; OFS : natural);
  subtype word is unsigned(W-1 downto 0);
  function bump(x : word) return word;
end package;
package body gp is
  function bump(x : word) return word is
  begin
    return x + OFS;
  end function;
end package body;

package p4 is new work.gp generic map (W => 4, OFS => 3);
package p6 is new work.gp generic map (W => 6, OFS => 37);

library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl08_generic_package_inst is
  port (a : in  std_logic_vector(3 downto 0);
        b : in  std_logic_vector(3 downto 0);
        y : out std_logic_vector(3 downto 0);
        z : out std_logic_vector(5 downto 0));
end entity;
architecture rtl of vhdl08_generic_package_inst is
begin
  y <= std_logic_vector(work.p4.bump(unsigned(a)));
  z <= std_logic_vector(work.p6.bump(unsigned(b & a(1 downto 0))));
end architecture;
