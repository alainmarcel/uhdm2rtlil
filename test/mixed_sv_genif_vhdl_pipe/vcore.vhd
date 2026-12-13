-- The VHDL core: a two-stage pipeline, (a + b) then XOR c, with a
-- synchronous reset.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity pipe2_core is
  generic (W : natural := 8);
  port (clk, rst : in  std_logic;
        a, b, c  : in  std_logic_vector(W-1 downto 0);
        y        : out std_logic_vector(W-1 downto 0));
end entity;

architecture rtl of pipe2_core is
  signal s1, c1 : std_logic_vector(W-1 downto 0);
begin
  process (clk)
  begin
    if rising_edge(clk) then
      if rst = '1' then
        s1 <= (others => '0'); c1 <= (others => '0'); y <= (others => '0');
      else
        s1 <= std_logic_vector(unsigned(a) + unsigned(b));
        c1 <= c;
        y  <= s1 xor c1;
      end if;
    end if;
  end process;
end architecture;
