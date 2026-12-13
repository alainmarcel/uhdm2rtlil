-- VHDL core: a small ALU (add, subtract, and, xor).
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity alu_core is
  port (op   : in  std_logic_vector(1 downto 0);
        a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;

architecture rtl of alu_core is
begin
  with op select y <=
    std_logic_vector(unsigned(a) + unsigned(b)) when "00",
    std_logic_vector(unsigned(a) - unsigned(b)) when "01",
    a and b                                     when "10",
    a xor b                                     when others;
end architecture;
