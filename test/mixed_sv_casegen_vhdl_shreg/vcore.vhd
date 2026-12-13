-- The VHDL core: an N-deep, W-wide shift register with a shift enable.
library ieee;
use ieee.std_logic_1164.all;

entity shreg_core is
  generic (W : natural := 1; N : natural := 2);
  port (clk, en : in  std_logic;
        d       : in  std_logic_vector(W-1 downto 0);
        q       : out std_logic_vector(W-1 downto 0));
end entity;

architecture rtl of shreg_core is
  type arr_t is array (0 to N-1) of std_logic_vector(W-1 downto 0);
  signal r : arr_t := (others => (others => '0'));
begin
  process (clk)
  begin
    if rising_edge(clk) then
      if en = '1' then
        r <= d & r(0 to N-2);
      end if;
    end if;
  end process;
  q <= r(N-1);
end architecture;
