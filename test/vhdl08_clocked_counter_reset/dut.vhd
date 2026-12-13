-- VHDL-2008 process(all) computing the next state with a conditional
-- assignment inside the process, and a clocked process with a synchronous
-- reset: a loadable up counter with a wrap flag.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl08_clocked_counter_reset is
  port (clk, rst, en, ld : in  std_logic;
        d                : in  std_logic_vector(3 downto 0);
        q                : out std_logic_vector(3 downto 0);
        wrap             : out std_logic);
end entity;

architecture rtl of vhdl08_clocked_counter_reset is
  signal cnt, nxt : unsigned(3 downto 0);
begin
  process (all)
  begin
    nxt <= unsigned(d) when ld = '1' else
           cnt + 1     when en = '1' else
           cnt;
  end process;

  process (clk)
  begin
    if rising_edge(clk) then
      if rst = '1' then
        cnt  <= (others => '0');
        wrap <= '0';
      else
        cnt  <= nxt;
        wrap <= (and cnt) and en and not ld;
      end if;
    end if;
  end process;
  q <= std_logic_vector(cnt);
end architecture;
