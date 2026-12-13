-- VHDL-2008 process(all): a combinational process with if/elsif/else and a
-- default, sensitive to every signal it reads.
library ieee;
use ieee.std_logic_1164.all;

entity vhdl08_process_all_mux is
  port (s    : in  std_logic_vector(1 downto 0);
        a, b : in  std_logic_vector(2 downto 0);
        y    : out std_logic_vector(2 downto 0);
        z    : out std_logic);
end entity;

architecture rtl of vhdl08_process_all_mux is
begin
  process (all)
  begin
    z <= '0';
    if s = "00" then
      y <= a;
    elsif s = "01" then
      y <= b;
    elsif s = "10" then
      y <= a and b;
      z <= a(0);
    else
      y <= a xor b;
      z <= b(2);
    end if;
  end process;
end architecture;
