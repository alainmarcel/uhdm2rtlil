-- Clocked-process shapes the edge lowering did not recognise (#2027):
--   * a concurrent `q <= d when rising_edge(clk);` (Surelog marks it
--     always_comb, so it never reached the lowering);
--   * statements AFTER the edge `if` in the same process, which are
--     combinational and may read a variable the edge `if` writes;
--   * several asynchronous arms (a set and a reset) before the edge;
--   * an edge `if` whose else only holds its target;
--   * temporaries computed before the edge `if` and read inside it;
--   * `q <= d when rising_edge(clk) else q;` / `else unaffected;`.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl_edge_shapes is
  port (clk, en : in  std_logic;
        d       : in  std_logic_vector(3 downto 0);
        q1, q2  : out std_logic_vector(3 downto 0);
        r4      : out std_logic_vector(3 downto 0);
        q5      : out std_logic_vector(3 downto 0);
        set, rst : in std_logic;
        q6      : out std_logic;
        q8      : out std_logic;
        q9      : out std_logic_vector(3 downto 0);
        q10, q11 : out std_logic_vector(1 downto 0));
end;

architecture rtl of vhdl_edge_shapes is
  signal s1, s2, s4 : std_logic_vector(3 downto 0);
  signal s6, s8 : std_logic;
  signal s9 : std_logic_vector(3 downto 0);
  signal s10, s11 : std_logic_vector(1 downto 0);
begin
  s1 <= d when rising_edge(clk);
  s2 <= not d when falling_edge(clk) and en = '1';
  q1 <= s1;
  q2 <= s2;

  -- A signal register and a combinational output of it.
  p4 : process (clk, s4) is
  begin
    if rising_edge(clk) then
      s4 <= d;
    end if;
    r4 <= std_logic_vector(unsigned(s4) + 1);
  end process;

  -- A variable register, read after the edge `if`.
  p5 : process (clk) is
    variable m : std_logic_vector(3 downto 0);
  begin
    if rising_edge(clk) then
      if en = '1' then
        m := d;
      end if;
    end if;
    q5 <= not m;
  end process;

  p6 : process (clk, set, rst) is
  begin
    if set = '1' then
      s6 <= '1';
    elsif rst /= '0' then
      s6 <= '0';
    elsif rising_edge(clk) then
      s6 <= s6 xor d(0);
    end if;
  end process;
  q6 <= s6;

  p8 : process (clk) is
  begin
    if rising_edge(clk) and en = '1' then
      s8 <= d(3);
    else
      s8 <= s8;
    end if;
  end process;
  q8 <= s8;

  p9 : process (clk, s9, d) is
    variable t : std_logic_vector(3 downto 0);
    variable par : std_logic;
  begin
    t := s9 xor d;
    par := '0';
    for i in 0 to 3 loop
      par := par xor t(i);
    end loop;
    if rising_edge(clk) then
      s9 <= s9(2 downto 0) & par;
    end if;
  end process;
  q9 <= s9;

  s10 <= d(1 downto 0) when rising_edge(clk) else s10;
  q10 <= s10;
  s11 <= d(3 downto 2) when falling_edge(clk) else unaffected;
  q11 <= s11;
end;
