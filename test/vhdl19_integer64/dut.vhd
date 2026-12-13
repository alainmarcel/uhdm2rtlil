-- VHDL-2019 64-bit INTEGER: an intermediate value above 2**31 computed with
-- integer arithmetic, the small result brought back to the ports.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl19_integer64 is
  port (a, b : in  std_logic_vector(3 downto 0);
        y    : out std_logic_vector(3 downto 0);
        z    : out std_logic_vector(3 downto 0));
end entity;
architecture rtl of vhdl19_integer64 is
  constant BIG : integer := 2**40;
begin
  process (all)
    variable t : integer;
  begin
    t := to_integer(unsigned(a)) * BIG + to_integer(unsigned(b)) * 2**33;
    y <= std_logic_vector(to_unsigned((t / 2**37) mod 16, 4));
    z <= std_logic_vector(to_unsigned((t / 2**33) mod 16, 4));
  end process;
end architecture;
