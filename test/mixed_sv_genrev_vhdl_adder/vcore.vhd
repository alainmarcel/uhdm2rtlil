-- The VHDL core: a registered adder with a carry out.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity addreg_core is
  generic (W : natural := 4);
  port (clk : in  std_logic;
        a   : in  std_logic_vector(W-1 downto 0);
        b   : in  std_logic_vector(W-1 downto 0);
        s   : out std_logic_vector(W-1 downto 0);
        co  : out std_logic);
end entity;

architecture rtl of addreg_core is
begin
  process (clk)
    variable t : unsigned(W downto 0);
  begin
    if rising_edge(clk) then
      t := resize(unsigned(a), W+1) + resize(unsigned(b), W+1);
      s  <= std_logic_vector(t(W-1 downto 0));
      co <= t(W);
    end if;
  end process;
end architecture;
