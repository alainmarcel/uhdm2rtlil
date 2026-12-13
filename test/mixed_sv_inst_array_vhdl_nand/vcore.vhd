-- The VHDL core: a bitwise NAND / XOR pair of W bits.
library ieee;
use ieee.std_logic_1164.all;

entity bitop_core is
  generic (W : positive := 8);
  port (a, b : in  std_logic_vector(W-1 downto 0);
        n, x : out std_logic_vector(W-1 downto 0));
end entity;

architecture rtl of bitop_core is
begin
  n <= a nand b;
  x <= a xor b;
end architecture;
