-- Reference only: the leaf, with t brought out as a port.
library ieee;
use ieee.std_logic_1164.all;
entity xref is
  port (a    : in  std_logic_vector(7 downto 0);
        y, t : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of xref is
begin
  u_l : entity work.vleaf port map (a => a, y => y);
  t <= a xor x"3c";
end architecture;
