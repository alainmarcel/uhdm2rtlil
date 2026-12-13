-- A variable of a PROTECTED type in a clocked process: its protected body's
-- variable is state the methods read and write, kept across clocks (#2044).
library ieee;
use ieee.std_logic_1164.all;

package acc_pkg is
  type acc_t is protected
    impure function add(a : std_logic_vector(3 downto 0)) return std_logic_vector;
    impure function clear return boolean;
    impure function get return std_logic_vector;
  end protected;
end package;

package body acc_pkg is
  type acc_t is protected body
    variable reg : std_logic_vector(7 downto 0) := x"00";

    impure function add(a : std_logic_vector(3 downto 0)) return std_logic_vector is
    begin
      reg := (reg(6 downto 0) & reg(7)) xor ("0000" & a);
      return reg;
    end function;

    impure function clear return boolean is
    begin
      reg := x"a5";
      return true;
    end function;

    impure function get return std_logic_vector is
    begin
      return reg;
    end function;
  end protected body;
end package body;

library ieee;
use ieee.std_logic_1164.all;
use work.acc_pkg.all;

entity vhdl_protected_type is
  port (clk : in  std_logic;
        sof : in  std_logic;
        d   : in  std_logic_vector(3 downto 0);
        o   : out std_logic_vector(7 downto 0);
        g   : out std_logic_vector(7 downto 0));
end;

architecture rtl of vhdl_protected_type is
begin
  process (clk)
    variable t  : acc_t;
    variable ok : boolean;
  begin
    if rising_edge(clk) then
      if sof = '1' then
        ok := t.clear;
      end if;
      o <= t.add(d);
      g <= t.get xor x"0f";
    end if;
  end process;
end;
