-- The VHDL core: an 8-bit Fibonacci LFSR with a parallel load and an
-- output XORed with a data input.
library ieee;
use ieee.std_logic_1164.all;

entity lfsr_core is
  port (clk, ld : in  std_logic;
        seed    : in  std_logic_vector(7 downto 0);
        din     : in  std_logic_vector(7 downto 0);
        q       : out std_logic_vector(7 downto 0));
end entity;

architecture rtl of lfsr_core is
  signal r : std_logic_vector(7 downto 0) := (others => '0');
begin
  process (clk)
  begin
    if rising_edge(clk) then
      if ld = '1' then
        r <= seed;
      else
        r <= r(6 downto 0) & (r(7) xor r(5) xor r(4) xor r(3));
      end if;
    end if;
  end process;
  q <= r xor din;
end architecture;
