-- VHDL-2008 lets an architecture READ its own OUT ports: y is output and
-- read back to compute z and w.
library ieee;
use ieee.std_logic_1164.all;

entity vhdl08_read_out_port is
  port (a, b : in  std_logic_vector(2 downto 0);
        y    : out std_logic_vector(2 downto 0);
        z    : out std_logic_vector(2 downto 0);
        w    : out std_logic);
end entity;

architecture rtl of vhdl08_read_out_port is
begin
  y <= a and b;
  z <= y xor a;
  process (all)
  begin
    w <= y(0) or y(2) or z(1);
  end process;
end architecture;
