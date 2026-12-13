-- VHDL-2008 'element and 'subtype attributes declaring locals: a variable
-- of a port's 'subtype, a signal of an array's 'element type.
library ieee;
use ieee.std_logic_1164.all;

entity vhdl08_element_subtype_attr is
  port (a, b : in  std_logic_vector(3 downto 0);
        y    : out std_logic_vector(3 downto 0);
        e    : out std_logic_vector(1 downto 0));
end entity;

architecture rtl of vhdl08_element_subtype_attr is
  type pair_t is array (0 to 1) of std_logic_vector(1 downto 0);
  signal p  : pair_t;
  signal el : p'element;
begin
  p  <= (a(3 downto 2), b(1 downto 0));
  el <= p(0) xor p(1);
  e  <= el;
  process (all)
    variable t : a'subtype;
  begin
    t := a;
    for i in t'range loop
      t(i) := t(i) xor b(t'high - i);
    end loop;
    y <= t;
  end process;
end architecture;
