-- VHDL-2008 implicit condition conversion (??): std_logic expressions used
-- directly as if / elsif / when conditions.
library ieee;
use ieee.std_logic_1164.all;

entity vhdl08_cond_conv_if is
  port (a, b, c, d : in  std_logic;
        v          : in  std_logic_vector(1 downto 0);
        y          : out std_logic_vector(1 downto 0);
        z          : out std_logic);
end entity;

architecture rtl of vhdl08_cond_conv_if is
begin
  process (all)
  begin
    if a and b then
      y <= v;
    elsif c xor d then
      y <= not v;
    elsif v(1) then
      y <= "01";
    else
      y <= v(0) & c;
    end if;
  end process;
  z <= d when a or c else b;
end architecture;
