-- VHDL-2008 conditional signal assignment (when/else) as a SEQUENTIAL
-- statement inside a process.
library ieee;
use ieee.std_logic_1164.all;

entity vhdl08_cond_assign_in_process is
  port (s    : in  std_logic_vector(1 downto 0);
        a, b : in  std_logic_vector(2 downto 0);
        y    : out std_logic_vector(2 downto 0));
end entity;

architecture rtl of vhdl08_cond_assign_in_process is
begin
  process (all)
  begin
    y <= a when s = "00" else
         b when s = "01" else
         not a when s(1) = '1' and s(0) = '0' else
         a or b;
  end process;
end architecture;
