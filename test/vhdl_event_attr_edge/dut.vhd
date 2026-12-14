-- The pre-1993 edge spelling `clk'event and clk = '1'` (#2027, GHDL
-- issue2273 mc8051's `elsif clk'event and clk = '1' and cen = '1'`): the
-- process was not recognised as clocked, stayed combinational, and
-- `clk'event` read as nothing.  q1: async reset and an enable ANDed in;
-- q2: the reversed order without a reset; q3: a falling edge.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl_event_attr_edge is
  port (clk : in  std_logic;
        rst : in  std_logic;
        cen : in  std_logic;
        d   : in  unsigned(3 downto 0);
        q1  : out unsigned(3 downto 0);
        q2  : out unsigned(3 downto 0);
        q3  : out unsigned(3 downto 0));
end entity;

architecture rtl of vhdl_event_attr_edge is
  signal h1, h2, r2, r3 : unsigned(3 downto 0);
begin
  process (clk, cen, rst)
  begin
    if rst = '1' then
      h1 <= (others => '0');
      h2 <= (others => '0');
    elsif clk'event and clk = '1' and cen = '1' then
      h1 <= d;
      h2 <= h1;
    end if;
  end process;

  process (clk)
  begin
    if clk = '1' and clk'event then
      r2 <= r2 + d;
    end if;
  end process;

  process (clk)
  begin
    if clk'event and clk = '0' then
      r3 <= d xor r2;
    end if;
  end process;

  q1 <= h1 and not h2;
  q2 <= r2;
  q3 <= r3;
end architecture;
