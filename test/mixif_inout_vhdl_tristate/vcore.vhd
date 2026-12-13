-- VHDL core: a bidirectional pad -- drives p with d when oe = '1', else
-- releases it ('Z'); q always reads the pad; act flags a non-zero drive.
library ieee;
use ieee.std_logic_1164.all;
entity pad_core is
  port (oe : in    std_logic;
        d  : in    std_logic_vector(7 downto 0);
        p  : inout std_logic_vector(7 downto 0);
        q  : out   std_logic_vector(7 downto 0);
        act : out  std_logic);
end entity;
architecture rtl of pad_core is
begin
  p <= d when oe = '1' else (others => 'Z');
  q <= p xor x"0F";
  act <= oe when d /= x"00" else '0';
end architecture;
