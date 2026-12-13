-- VHDL-2008 matching selected assignment (with/select?) with '-' choices,
-- as a sequential statement inside a process: a 4-to-2 priority encoder.
library ieee;
use ieee.std_logic_1164.all;

entity vhdl08_select_q_in_process is
  port (req : in  std_logic_vector(3 downto 0);
        d   : in  std_logic_vector(1 downto 0);
        idx : out std_logic_vector(1 downto 0));
end entity;

architecture rtl of vhdl08_select_q_in_process is
begin
  process (all)
  begin
    with req select? idx <=
      "11" when "1---",
      "10" when "01--",
      "01" when "001-",
      "00" when "0001",
      d    when others;
  end process;
end architecture;
