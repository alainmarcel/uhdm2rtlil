-- The VHDL core: a 3-to-8 one-hot decoder with enable, and one plus the index
-- of the highest set request (a priority encoder, 0 = none) in the same entity.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity dec_core is
  port (en  : in  std_logic;
        sel : in  std_logic_vector(2 downto 0);
        req : in  std_logic_vector(7 downto 0);
        oh  : out std_logic_vector(7 downto 0);
        hi  : out std_logic_vector(3 downto 0));
end entity;

architecture rtl of dec_core is
begin
  process (en, sel)
  begin
    oh <= (others => '0');
    if en = '1' then
      oh(to_integer(unsigned(sel))) <= '1';
    end if;
  end process;
  process (req)
  begin
    hi <= "0000";
    for i in 0 to 7 loop
      if req(i) = '1' then
        hi <= std_logic_vector(to_unsigned(i + 1, 4));
      end if;
    end loop;
  end process;
end architecture;
