-- Reference only (GHDL cannot override a real generic from the command
-- line): the core with GAIN => 2.75, which is what top.sv passes.
library ieee;
use ieee.std_logic_1164.all;
entity gain_ref is
  port (a : in  std_logic_vector(7 downto 0);
        y : out std_logic_vector(11 downto 0));
end entity;
architecture rtl of gain_ref is
begin
  u : entity work.gain_core generic map (GAIN => 2.75) port map (a => a, y => y);
end architecture;
