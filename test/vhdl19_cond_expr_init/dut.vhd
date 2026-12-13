-- VHDL-2019 conditional expressions in declarations: constant and (function)
-- variable initial values written `x when c else y`, the condition on a generic.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity ce_child is
  generic (W : natural := 4);
  port (a : in  unsigned(3 downto 0);
        y : out unsigned(3 downto 0));
end entity;
architecture rtl of ce_child is
  constant K : natural := 3 when W > 4 else 5;
  constant M : unsigned(3 downto 0) := "1010" when W = 4 else "0110" when W = 6 else "1111";
  function f(x : unsigned(3 downto 0)) return unsigned is
    variable v : unsigned(3 downto 0) := "0001" when K = 3 else "0010";
  begin
    v := v + x;
    return (v + K) xor M;
  end function;
begin
  y <= f(a);
end architecture;

library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
entity vhdl19_cond_expr_init is
  port (a  : in  std_logic_vector(3 downto 0);
        y4, y6, y8 : out std_logic_vector(3 downto 0));
end entity;
architecture rtl of vhdl19_cond_expr_init is
  signal o4, o6, o8 : unsigned(3 downto 0);
begin
  u4 : entity work.ce_child generic map (W => 4) port map (unsigned(a), o4);
  u6 : entity work.ce_child generic map (W => 6) port map (unsigned(a), o6);
  u8 : entity work.ce_child generic map (W => 8) port map (unsigned(a), o8);
  y4 <= std_logic_vector(o4);
  y6 <= std_logic_vector(o6);
  y8 <= std_logic_vector(o8);
end architecture;
