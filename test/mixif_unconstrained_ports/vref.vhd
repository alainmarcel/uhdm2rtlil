-- Reference only: the core twice, at the widths top.sv binds (4 and 12).
library ieee;
use ieee.std_logic_1164.all;
entity uref is
  port (a4, b4   : in  std_logic_vector(3 downto 0);
        a12, b12 : in  std_logic_vector(11 downto 0);
        s4       : out std_logic_vector(3 downto 0);
        s12      : out std_logic_vector(11 downto 0);
        co4, co12 : out std_logic);
end entity;
architecture rtl of uref is
begin
  u4  : entity work.add_core generic map (W => 4)
    port map (a => a4, b => b4, s => s4, co => co4);
  u12 : entity work.add_core generic map (W => 12)
    port map (a => a12, b => b12, s => s12, co => co12);
end architecture;
