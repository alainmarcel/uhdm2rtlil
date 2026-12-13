-- VHDL-2019 conditional expression in a return statement:
-- `return a when c else b when d else e;`.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl19_cond_expr_return is
  port (a, b : in  std_logic_vector(3 downto 0);
        s    : in  std_logic_vector(1 downto 0);
        y    : out std_logic_vector(3 downto 0));
end entity;
architecture rtl of vhdl19_cond_expr_return is
  function pick(x, z : unsigned(3 downto 0); sel : std_logic_vector(1 downto 0))
    return unsigned is
  begin
    return x + z when sel = "00" else
           x - z when sel = "01" else
           x and z when sel(1) = '1' and x(0) = '1' else
           not x;
  end function;
begin
  y <= std_logic_vector(pick(unsigned(a), unsigned(b), s));
end architecture;
