-- VHDL-2008 expressions in a port map: logical expressions, a
-- concatenation, a numeric_std sum and a conversion as port actuals.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity v08pm_sub is
  port (p, q : in  std_logic_vector(3 downto 0);
        c    : in  std_logic;
        r    : out std_logic_vector(3 downto 0));
end entity;

architecture rtl of v08pm_sub is
begin
  r <= p xor q when c = '1' else p and q;
end architecture;

library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl08_portmap_expr is
  port (a : in  std_logic_vector(2 downto 0);
        b : in  std_logic_vector(3 downto 0);
        s : in  std_logic;
        y : out std_logic_vector(3 downto 0));
end entity;

architecture rtl of vhdl08_portmap_expr is
begin
  u : entity work.v08pm_sub
    port map (p => a & s,
              q => std_logic_vector(unsigned(b) + 1),
              c => s xor a(0),
              r => y);
end architecture;
