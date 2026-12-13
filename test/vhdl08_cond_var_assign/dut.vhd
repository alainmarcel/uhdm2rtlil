-- VHDL-2008 conditional VARIABLE assignment (v := x when c else y) inside a
-- process, the variable then read by a later statement.
library ieee;
use ieee.std_logic_1164.all;

entity vhdl08_cond_var_assign is
  port (s    : in  std_logic_vector(1 downto 0);
        a, b : in  std_logic_vector(2 downto 0);
        y    : out std_logic_vector(2 downto 0);
        p    : out std_logic);
end entity;

architecture rtl of vhdl08_cond_var_assign is
begin
  process (all)
    variable v : std_logic_vector(2 downto 0);
  begin
    v := a when s(0) = '1' else b;
    v := not v when s(1) = '1' else v;
    y <= v;
    p <= v(0) xor v(1) xor v(2);
  end process;
end architecture;
