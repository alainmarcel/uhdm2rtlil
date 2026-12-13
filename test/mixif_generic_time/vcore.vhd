-- VHDL core: a divider whose ratio is a TIME generic divided by the clock
-- period (PERIOD / 10 ns) -- the usual way a time generic reaches logic.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
entity tick_core is
  generic (PERIOD : time := 40 ns);
  port (clk, rst : in  std_logic;
        cnt      : out std_logic_vector(3 downto 0);
        tick     : out std_logic);
end entity;
architecture rtl of tick_core is
  constant N : natural := PERIOD / 10 ns;
  signal c : unsigned(3 downto 0);
begin
  process (clk) begin
    if rising_edge(clk) then
      if rst = '1' or c = N - 1 then c <= (others => '0');
      else c <= c + 1;
      end if;
    end if;
  end process;
  cnt  <= std_logic_vector(c);
  tick <= '1' when c = N - 1 else '0';
end architecture;
