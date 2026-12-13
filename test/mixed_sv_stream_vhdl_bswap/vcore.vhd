-- The VHDL core: byte-swap a 32-bit word, or swap halves, by mode.
library ieee;
use ieee.std_logic_1164.all;

entity bswap_core is
  port (x    : in  std_logic_vector(31 downto 0);
        half : in  std_logic;
        y    : out std_logic_vector(31 downto 0));
end entity;

architecture rtl of bswap_core is
begin
  y <= x(15 downto 0) & x(31 downto 16) when half = '1' else
       x(7 downto 0) & x(15 downto 8) & x(23 downto 16) & x(31 downto 24);
end architecture;
