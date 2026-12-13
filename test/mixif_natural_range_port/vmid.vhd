-- A VHDL entity with RANGED INTEGER ports (natural range 0 to 255), which
-- synthesize to 8 bits.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
entity nat_mid is
  port (a, b : in  natural range 0 to 255;
        y    : out natural range 0 to 255);
end entity;
architecture rtl of nat_mid is
  signal yv : std_logic_vector(7 downto 0);
begin
  u : entity work.badd_core
    port map (a => std_logic_vector(to_unsigned(a, 8)),
              b => std_logic_vector(to_unsigned(b, 8)), y => yv);
  y <= to_integer(unsigned(yv));
end architecture;
