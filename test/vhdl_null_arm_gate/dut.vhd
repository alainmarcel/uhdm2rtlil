-- A `null` arm in an async-reset clocked process gates every arm after
-- it and the edge (#2027).  q1: the gate comes before the reset (GHDL
-- dff08), so the reset is `rst and en`; q2: it comes after the reset
-- (GHDL issue964), so it is only a clock enable.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl_null_arm_gate is
  port (clk : in  std_logic;
        rst : in  std_logic;
        en  : in  std_logic;
        ce  : in  std_logic;
        d   : in  unsigned(3 downto 0);
        q1  : out unsigned(3 downto 0);
        q2  : out unsigned(3 downto 0));
end entity;

architecture rtl of vhdl_null_arm_gate is
  signal c1 : unsigned(3 downto 0);
  signal c2 : unsigned(3 downto 0);
begin
  process (clk, rst)
  begin
    if en = '0' then
      null;
    elsif rst = '1' then
      c1 <= x"5";
    elsif rising_edge(clk) then
      c1 <= c1 + d;
    end if;
  end process;

  process (clk, rst)
  begin
    if rst = '1' then
      c2 <= x"0";
    elsif ce /= '1' then
      -- hold
    elsif rising_edge(clk) then
      c2 <= c2 xor d;
    end if;
  end process;

  q1 <= c1;
  q2 <= c2;
end architecture;
