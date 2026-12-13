-- VHDL drives an SV `real` port with a constant real value (VHDL real maps
-- to SV real in Questa / Xcelium; not synthesizable in Vivado).
library ieee;
use ieee.std_logic_1164.all;
entity mixif_sv_real_port is
  port (a : in  std_logic_vector(7 downto 0);
        y : out std_logic_vector(9 downto 0));
end entity;
architecture rtl of mixif_sv_real_port is
  component scale_sv is
    port (a    : in  std_logic_vector(7 downto 0);
          gain : in  real;
          y    : out std_logic_vector(9 downto 0));
  end component;
  constant G : real := 3.0;
begin
  u : scale_sv port map (a => a, gain => G, y => y);
end architecture;
