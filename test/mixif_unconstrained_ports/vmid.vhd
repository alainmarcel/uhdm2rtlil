-- A VHDL entity with UNCONSTRAINED ports: each instance takes its widths
-- from the SV actuals, and sizes the core from a'length.
library ieee;
use ieee.std_logic_1164.all;
entity uadd is
  port (a, b : in  std_logic_vector;
        s    : out std_logic_vector;
        co   : out std_logic);
end entity;
architecture rtl of uadd is
begin
  u : entity work.add_core generic map (W => a'length)
    port map (a => a, b => b, s => s, co => co);
end architecture;
