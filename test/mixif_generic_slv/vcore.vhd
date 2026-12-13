-- VHDL core: whitening with a STD_LOGIC_VECTOR generic key.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
entity key_core is
  generic (KEY : std_logic_vector(7 downto 0) := x"00");
  port (a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of key_core is
begin
  y <= std_logic_vector(unsigned(a xor KEY) + unsigned(b));
end architecture;
