-- Function locals whose size the reader must recover (#2030):
--   * a local sized by an unconstrained formal's range (`reg'range`),
--   * a string local, whose typespec arrives with no range,
--   * a local first written inside a `case` and returned after it.
library ieee;
use ieee.std_logic_1164.all;

package fls is
  function adv(reg : std_logic_vector) return std_logic_vector;
  function pick(i : integer; k : character) return std_logic;
  function lett(sel : std_logic_vector(1 downto 0)) return character;
end package;

package body fls is
  function adv(reg : std_logic_vector) return std_logic_vector is
    variable ret : std_logic_vector(reg'range);
  begin
    ret(reg'left downto 1) := reg(reg'left - 1 downto 0);
    ret(0) := reg(7) xnor reg(5);
    return ret;
  end function;

  function pick(i : integer; k : character) return std_logic is
    variable s : string(1 to 4) := "abcd";
  begin
    if s(i + 1) = k then
      return '1';
    end if;
    return '0';
  end function;

  function lett(sel : std_logic_vector(1 downto 0)) return character is
    variable c : character;
  begin
    case sel is
      when "00" => c := 'a';
      when "01" => c := 'b';
      when "10" => c := 'q';
      when others => c := 'z';
    end case;
    return c;
  end function;
end package body;

library ieee;
use ieee.std_logic_1164.all;
use work.fls.all;

entity vhdl_func_local_sizes is
  port (r   : in  std_logic_vector(7 downto 0);
        o   : out std_logic_vector(7 downto 0);
        i   : in  integer range 0 to 3;
        hc  : out std_logic;
        hb  : out std_logic;
        sel : in  std_logic_vector(1 downto 0);
        eq  : out std_logic;
        eb  : out std_logic);
end entity;

architecture a of vhdl_func_local_sizes is
begin
  o  <= adv(r);
  hc <= pick(i, 'c');
  hb <= pick(i, 'b');
  eq <= '1' when lett(sel) = 'q' else '0';
  eb <= '1' when lett(sel) = 'b' else '0';
end architecture;
