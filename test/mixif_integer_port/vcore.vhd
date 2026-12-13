-- VHDL core with INTEGER ports (32-bit two's complement once synthesized).
library ieee;
use ieee.std_logic_1164.all;
entity int_core is
  port (a, b : in  integer;
        y    : out integer;
        neg  : out std_logic);
end entity;
architecture rtl of int_core is
begin
  y   <= a - b;
  neg <= '1' when a < b else '0';
end architecture;
