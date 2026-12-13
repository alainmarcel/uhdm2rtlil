-- VHDL-2008 clocked process with an ASYNCHRONOUS reset tested through the
-- implicit ?? condition (`if rst then`), and a conditional variable
-- assignment choosing the shift direction: a 4-bit bidirectional shifter.
library ieee;
use ieee.std_logic_1164.all;

entity vhdl08_async_reset_shift is
  port (clk, rst, dir, si : in  std_logic;
        q                 : out std_logic_vector(3 downto 0));
end entity;

architecture rtl of vhdl08_async_reset_shift is
  signal r : std_logic_vector(3 downto 0);
begin
  process (clk, rst)
    variable v : std_logic_vector(3 downto 0);
  begin
    if rst then
      r <= "1001";
    elsif rising_edge(clk) then
      v := r(2 downto 0) & si when dir = '1' else si & r(3 downto 1);
      r <= v;
    end if;
  end process;
  q <= r;
end architecture;
