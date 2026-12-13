-- The VHDL core: an up/down counter with synchronous reset, enable and
-- load.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity cnt_core is
  generic (W : natural := 4);
  port (clk, rst, en, up, ld : in  std_logic;
        d                    : in  std_logic_vector(W-1 downto 0);
        q                    : out std_logic_vector(W-1 downto 0));
end entity;

architecture rtl of cnt_core is
  signal r : unsigned(W-1 downto 0);
begin
  process (clk)
  begin
    if rising_edge(clk) then
      if rst = '1' then
        r <= (others => '0');
      elsif ld = '1' then
        r <= unsigned(d);
      elsif en = '1' then
        if up = '1' then r <= r + 1; else r <= r - 1; end if;
      end if;
    end if;
  end process;
  q <= std_logic_vector(r);
end architecture;
