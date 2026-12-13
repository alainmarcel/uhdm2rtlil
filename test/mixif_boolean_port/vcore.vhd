-- VHDL core with BOOLEAN ports (one bit once synthesized).
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
entity cmp_core is
  port (a, b   : in  std_logic_vector(7 downto 0);
        signd  : in  boolean;
        lt, eq : out boolean);
end entity;
architecture rtl of cmp_core is
begin
  lt <= signed(a) < signed(b) when signd else unsigned(a) < unsigned(b);
  eq <= a = b;
end architecture;
