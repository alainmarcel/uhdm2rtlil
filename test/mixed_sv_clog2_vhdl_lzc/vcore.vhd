-- The VHDL core: count leading zeros of a 16-bit word (16 for zero).
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity lzc_core is
  port (x : in  std_logic_vector(15 downto 0);
        n : out std_logic_vector(4 downto 0));
end entity;

architecture rtl of lzc_core is
begin
  process (x)
    variable c    : natural range 0 to 16;
    variable done : boolean;
  begin
    c := 0; done := false;
    for i in 15 downto 0 loop
      if not done then
        if x(i) = '1' then done := true; else c := c + 1; end if;
      end if;
    end loop;
    n <= std_logic_vector(to_unsigned(c, 5));
  end process;
end architecture;
