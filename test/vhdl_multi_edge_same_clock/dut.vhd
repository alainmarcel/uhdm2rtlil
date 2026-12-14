-- Several edge `if`s on one clock in one process: one activation runs them
-- in order, so a later one overrides an earlier one (GHDL issue1563,
-- issue1235).
library ieee;
use ieee.std_logic_1164.all;

entity vhdl_multi_edge_same_clock is
  port (
    clk, ce, valid : in  std_logic;
    d              : in  std_logic_vector(3 downto 0);
    e              : in  std_logic_vector(1 downto 0);
    got            : out std_logic;
    q              : out std_logic_vector(3 downto 0));
end entity;

architecture rtl of vhdl_multi_edge_same_clock is
begin
  process (clk)
  begin
    if rising_edge(clk) then
      got <= '0';
      q <= d;
    end if;
    if rising_edge(clk) and ce = '1' then
      if valid = '1' then
        got <= '1';
      end if;
      q(1 downto 0) <= e;
    end if;
  end process;
end architecture;
