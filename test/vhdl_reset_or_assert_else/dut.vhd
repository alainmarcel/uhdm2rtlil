-- Two async-reset clocked-process shapes that were refused (#2027):
-- c1's reset is an `or` of two signals (GHDL issue1978), c2's edge arm
-- has an `else` that only asserts (GHDL issue1273 assert6), which
-- synthesis drops.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl_reset_or_assert_else is
  port (clk : in  std_logic;
        rst : in  std_logic;
        z   : in  std_logic;
        en  : in  std_logic;
        d   : in  unsigned(3 downto 0);
        q1  : out unsigned(3 downto 0);
        q2  : out unsigned(3 downto 0));
end entity;

architecture rtl of vhdl_reset_or_assert_else is
  signal c1 : unsigned(3 downto 0);
  signal c2 : unsigned(3 downto 0);
begin
  process (clk, rst, z)
  begin
    if rst = '1' or z = '1' then
      c1 <= x"3";
    elsif rising_edge(clk) and en = '1' then
      c1 <= c1 + d;
    end if;
  end process;

  process (clk, rst)
  begin
    if rst = '1' then
      c2 <= x"0";
    elsif rising_edge(clk) and en = '1' then
      c2 <= c2 xor d;
    else
      assert d /= x"f" or en = '0';
    end if;
  end process;

  q1 <= c1;
  q2 <= c2;
end architecture;
