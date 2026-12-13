-- Reference only (GHDL cannot override a time generic from the command
-- line): the core with PERIOD => 120 ns, which is what top.sv passes.
library ieee;
use ieee.std_logic_1164.all;
entity tick_ref is
  port (clk, rst : in  std_logic;
        cnt      : out std_logic_vector(3 downto 0);
        tick     : out std_logic);
end entity;
architecture rtl of tick_ref is
begin
  u : entity work.tick_core generic map (PERIOD => 120 ns)
    port map (clk => clk, rst => rst, cnt => cnt, tick => tick);
end architecture;
