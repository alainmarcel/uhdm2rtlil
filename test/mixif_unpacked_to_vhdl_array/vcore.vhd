-- VHDL core: pick one of four bytes, and its difference with the next.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity pick_core is
  port (sel            : in  std_logic_vector(1 downto 0);
        d0, d1, d2, d3 : in  std_logic_vector(7 downto 0);
        y, z           : out std_logic_vector(7 downto 0));
end entity;

architecture rtl of pick_core is
begin
  with sel select y <= d0 when "00", d1 when "01", d2 when "10", d3 when others;
  with sel select z <=
    std_logic_vector(unsigned(d0) - unsigned(d1)) when "00",
    std_logic_vector(unsigned(d1) - unsigned(d2)) when "01",
    std_logic_vector(unsigned(d2) - unsigned(d3)) when "10",
    std_logic_vector(unsigned(d3) - unsigned(d0)) when others;
end architecture;
