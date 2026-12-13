-- Object ranges taken from other objects: a variable over a port's 'range,
-- a signal of a port's 'subtype, a loop over 'reverse_range and a
-- variable declared with 'element.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl19_range_of_object is
  port (a : in  std_logic_vector(5 downto 2);
        b : in  std_logic_vector(0 to 3);
        y : out std_logic_vector(3 downto 0);
        z : out std_logic_vector(3 downto 0));
end entity;
architecture rtl of vhdl19_range_of_object is
  signal t : a'subtype;
begin
  t <= a xor b;
  process (all)
    variable r : std_logic_vector(b'range);
    variable e : t'element;
    variable i : natural;
  begin
    i := 0;
    for k in t'reverse_range loop
      r(i) := t(k);
      i := i + 1;
    end loop;
    e := r(0) and r(3);
    y <= r;
    z <= t(5 downto 3) & e;
  end process;
end architecture;
