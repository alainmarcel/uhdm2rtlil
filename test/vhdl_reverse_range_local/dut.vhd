-- A function local declared over a formal's 'reverse_range, and an alias
-- over it, are ASCENDING: x(i) of a (0 to 7) local is bit 7 - i (#2030).
-- Both functions return their argument bit-reversed.
library ieee;
use ieee.std_logic_1164.all;
entity vhdl_reverse_range_local is
  port (inp : in std_logic_vector(7 downto 0);
        y, z : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of vhdl_reverse_range_local is
  function reverse_vector(inp : std_logic_vector) return std_logic_vector is
    variable ret : std_logic_vector(inp'reverse_range);
  begin
    for i in inp'range loop
      ret(i) := inp(i);
    end loop;
    return ret;
  end function;
  function reverse_any_vector (a: in std_logic_vector) return std_logic_vector is
    variable result: std_logic_vector(a'range);
    alias aa: std_logic_vector(a'reverse_range) is a;
  begin
    for i in aa'range loop
      result(i) := aa(i);
    end loop;
    return result;
  end;
begin
  y <= reverse_vector(inp);
  z <= reverse_any_vector(inp);
end architecture;
