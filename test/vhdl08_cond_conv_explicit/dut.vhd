-- VHDL-2008 explicit condition operator ?? converting std_ulogic to
-- boolean, in a boolean signal, a function argument and a loop exit.
library ieee;
use ieee.std_logic_1164.all;

entity vhdl08_cond_conv_explicit is
  port (a, b, c : in  std_logic;
        v       : in  std_logic_vector(3 downto 0);
        y       : out std_logic;
        n       : out std_logic_vector(2 downto 0));
end entity;

architecture rtl of vhdl08_cond_conv_explicit is
  function sel(cond : boolean; x, y : std_logic) return std_logic is
  begin
    if cond then return x; else return y; end if;
  end function;
  signal bb : boolean;
begin
  bb <= ?? (a and not b);
  y  <= sel(?? c, a, b) when bb = false else c;
  process (all)
    variable cnt : natural range 0 to 4;
  begin
    cnt := 0;
    for i in 0 to 3 loop
      exit when ?? v(i);
      cnt := cnt + 1;
    end loop;
    case cnt is
      when 0 => n <= "000";
      when 1 => n <= "001";
      when 2 => n <= "010";
      when 3 => n <= "011";
      when others => n <= "100";
    end case;
  end process;
end architecture;
