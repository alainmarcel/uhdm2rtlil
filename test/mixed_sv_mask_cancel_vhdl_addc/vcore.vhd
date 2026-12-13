-- The VHDL core: an adder with carry in and carry out.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity addc_core is
  port (a, b : in  std_logic_vector(7 downto 0);
        ci   : in  std_logic;
        s    : out std_logic_vector(7 downto 0);
        co   : out std_logic);
end entity;

architecture rtl of addc_core is
  signal t : unsigned(8 downto 0);
begin
  t  <= ('0' & unsigned(a)) + ('0' & unsigned(b)) + ("" & ci);
  s  <= std_logic_vector(t(7 downto 0));
  co <= t(8);
end architecture;
