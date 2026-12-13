-- A VHDL entity whose ports are numeric_std SIGNED.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
entity smac_mid is
  port (a, b, c : in  signed(7 downto 0);
        p       : out signed(15 downto 0);
        lt      : out std_logic);
end entity;
architecture rtl of smac_mid is
  signal pv : std_logic_vector(15 downto 0);
begin
  u : entity work.smac_core
    port map (a => std_logic_vector(a), b => std_logic_vector(b),
              c => std_logic_vector(c), p => pv, lt => lt);
  p <= signed(pv);
end architecture;
