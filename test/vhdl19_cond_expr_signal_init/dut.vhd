-- VHDL-2019 conditional expression as a signal's initial value and inside
-- an aggregate-free constant table, selecting a register's reset value.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl19_cond_expr_signal_init is
  generic (FAST : boolean := true);
  port (clk : in  std_logic;
        rst : in  std_logic;
        d   : in  std_logic_vector(3 downto 0);
        q   : out std_logic_vector(3 downto 0));
end entity;
architecture rtl of vhdl19_cond_expr_signal_init is
  constant RV : unsigned(3 downto 0) := "0110" when FAST else "1001";
  constant ST : natural := 3 when FAST else 1;
  signal r : unsigned(3 downto 0) := "0110" when FAST else "1001";
begin
  process (clk)
  begin
    if rising_edge(clk) then
      if rst = '1' then
        r <= RV;
      else
        r <= r + ST + unsigned(d);
      end if;
    end if;
  end process;
  q <= std_logic_vector(r);
end architecture;
