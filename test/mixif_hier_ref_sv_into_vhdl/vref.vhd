-- Reference only: the core plus t brought out as a port, which is what
-- top.sv reads through the hierarchical reference u.t.
library ieee;
use ieee.std_logic_1164.all;
entity href is
  port (a, b : in  std_logic_vector(7 downto 0);
        y, t : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of href is
begin
  u : entity work.hcore port map (a => a, b => b, y => y);
  t <= a xor b;
end architecture;
