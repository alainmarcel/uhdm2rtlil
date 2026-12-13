-- The VHDL core: a multiply-accumulate register with synchronous clear.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity mac_core is
  generic (W : natural := 4; AW : natural := 10);
  port (clk, clr, en : in  std_logic;
        a, b         : in  std_logic_vector(W-1 downto 0);
        acc          : out std_logic_vector(AW-1 downto 0));
end entity;

architecture rtl of mac_core is
  signal r : unsigned(AW-1 downto 0);
begin
  process (clk)
  begin
    if rising_edge(clk) then
      if clr = '1' then
        r <= (others => '0');
      elsif en = '1' then
        r <= r + resize(unsigned(a) * unsigned(b), AW);
      end if;
    end if;
  end process;
  acc <= std_logic_vector(r);
end architecture;
