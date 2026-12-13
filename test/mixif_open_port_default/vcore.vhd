-- VHDL core: an enabled accumulator.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
entity acc_core is
  port (clk : in  std_logic;
        d   : in  std_logic_vector(7 downto 0);
        q   : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of acc_core is
  signal r : unsigned(7 downto 0) := (others => '0');
begin
  process (clk) begin
    if rising_edge(clk) then r <= r + unsigned(d); end if;
  end process;
  q <= std_logic_vector(r);
end architecture;
