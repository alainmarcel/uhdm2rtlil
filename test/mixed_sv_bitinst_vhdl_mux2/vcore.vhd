-- The VHDL core: a W-bit 2:1 multiplexer plus the AND of the two inputs.
library ieee;
use ieee.std_logic_1164.all;

entity mux2_core is
  generic (W : natural := 8);
  port (s    : in  std_logic;
        a, b : in  std_logic_vector(W-1 downto 0);
        y, m : out std_logic_vector(W-1 downto 0));
end entity;

architecture rtl of mux2_core is
begin
  y <= b when s = '1' else a;
  m <= a and b;
end architecture;
