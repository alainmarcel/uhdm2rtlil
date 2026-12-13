-- VHDL-2008 selected signal assignment (with/select) as a SEQUENTIAL
-- statement inside a process.
library ieee;
use ieee.std_logic_1164.all;

entity vhdl08_select_in_process is
  port (s    : in  std_logic_vector(1 downto 0);
        a, b : in  std_logic_vector(2 downto 0);
        y    : out std_logic_vector(2 downto 0));
end entity;

architecture rtl of vhdl08_select_in_process is
begin
  process (all)
  begin
    with s select y <=
      a       when "00",
      b       when "01",
      a nor b when "10",
      b(1 downto 0) & a(2) when others;
  end process;
end architecture;
