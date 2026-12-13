-- VHDL-2019 inferred constraints: a signal, a variable and a constant of an
-- unconstrained array type take their range from the initial value.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl19_inferred_constraint is
  port (a : in  std_logic_vector(7 downto 0);
        y : out std_logic_vector(7 downto 0);
        z : out std_logic_vector(3 downto 0));
end entity;
architecture rtl of vhdl19_inferred_constraint is
  constant K : unsigned := x"0f";
  signal   s : unsigned := x"a5";
begin
  process (all)
    variable v : std_logic_vector := "1001";
  begin
    v := v xor a(7 downto 4);
    z <= v;
  end process;
  y <= std_logic_vector((unsigned(a) and K) + (s xor unsigned(a)));
end architecture;
