-- The VHDL core: an ALU whose opcode is a 2-bit vector.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity alu2_core is
  port (a, b : in  std_logic_vector(7 downto 0);
        op   : in  std_logic_vector(1 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;

architecture rtl of alu2_core is
begin
  process (all)
  begin
    case op is
      when "00"   => y <= std_logic_vector(unsigned(a) + unsigned(b));
      when "01"   => y <= a or b;
      when "10"   => y <= std_logic_vector(shift_left(unsigned(a), to_integer(unsigned(b(2 downto 0)))));
      when others => y <= not (a and b);
    end case;
  end process;
end architecture;
