-- The VHDL core: the sum of four 4-bit fields of a flat 16-bit vector.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity sum4_core is
  port (v : in  std_logic_vector(15 downto 0);
        s : out std_logic_vector(5 downto 0));
end entity;

architecture rtl of sum4_core is
begin
  process (v)
    variable acc : unsigned(5 downto 0);
  begin
    acc := (others => '0');
    for i in 0 to 3 loop
      acc := acc + unsigned(v(4*i+3 downto 4*i));
    end loop;
    s <= std_logic_vector(acc);
  end process;
end architecture;
