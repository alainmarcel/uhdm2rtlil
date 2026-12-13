-- A procedure and an impure function declared in a clocked process assign
-- the process's variables; the caller sees the new values at once and the
-- variables keep them across clocks.
library ieee;
use ieee.std_logic_1164.all;

entity vhdl_subprogram_process_var is
  port (clk : in  std_logic;
        d   : in  std_logic_vector(3 downto 0);
        e   : in  std_logic_vector(5 downto 0);
        o1  : out std_logic_vector(3 downto 0);
        o2  : out std_logic_vector(5 downto 0);
        o3  : out std_logic_vector(5 downto 0));
end;

architecture rtl of vhdl_subprogram_process_var is
begin
  -- procedure, unconstrained formal
  p1 : process (clk)
    variable s : std_logic_vector(3 downto 0) := "0000";
    procedure mix(a : std_logic_vector) is
    begin
      s := (s(2 downto 0) & s(3)) xor a;
    end procedure;
  begin
    if rising_edge(clk) then
      mix(d);
      o1 <= s;
    end if;
  end process;

  -- impure function writing the process variable it returns
  p2 : process (clk)
    variable r : std_logic_vector(5 downto 0) := "000000";
    impure function step(a : std_logic_vector(5 downto 0)) return std_logic_vector is
    begin
      r := (r(4 downto 0) & r(5)) xor a;
      return not r;
    end function;
  begin
    if rising_edge(clk) then
      o2 <= step(e);
      o3 <= r;
    end if;
  end process;
end;
