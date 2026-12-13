-- VHDL core with an INTERNAL signal t (not a port).
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
entity hcore is
  port (a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of hcore is
  signal t : std_logic_vector(7 downto 0);
begin
  t <= a xor b;
  y <= std_logic_vector(unsigned(t) + unsigned(a));
end architecture;
