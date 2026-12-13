-- A VHDL entity whose generic K is set by an SV defparam two levels up.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
entity kmul is
  generic (K : natural := 1);
  port (a : in  std_logic_vector(7 downto 0);
        y : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of kmul is
begin
  y <= std_logic_vector(resize(unsigned(a) * to_unsigned(K, 4), 8) + K);
end architecture;
