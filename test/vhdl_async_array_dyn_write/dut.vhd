-- Dynamic writes into ELEMENTS of a VHDL array signal with an async reset
-- (#2027, GhdlSynth issue2273 mc8051's `gprbit` / `tcon` / `scon`).  Three
-- bugs: the aggregate reset `g <= (others => ..)` did not keep the array out
-- of memory inference (a VHDL process has a level sensitivity list, so the
-- async-reset test never fired) and the reset was lost; a dynamic BIT index
-- `g(i)(j)` was a read; and a dynamic element write put the registered
-- value back over the loop's earlier bit writes.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl_async_array_dyn_write is
  port (clk, reset, cen : in std_logic;
        d : in unsigned(3 downto 0);
        a : in unsigned(1 downto 0);
        q : out unsigned(3 downto 0));
end entity;

architecture rtl of vhdl_async_array_dyn_write is
  type arr_t is array (0 to 3) of std_logic_vector(3 downto 0);
  signal g : arr_t;
  signal c : unsigned(3 downto 0);
begin
  process (reset, clk)
  begin
    if reset = '1' then
      g <= (others => (others => '0'));
      c <= x"0";
    elsif rising_edge(clk) and cen = '1' then
      for i in 0 to 3 loop
        g(i)(0) <= g(i)(0) or d(i);
      end loop;
      case d(3 downto 2) is
        when "01" => g(to_integer(a)) <= std_logic_vector(d);
        when "10" => g(to_integer(a))(to_integer(a)) <= d(0);
        when "11" => g(1)(to_integer(d(1 downto 0))) <= d(1);
        when others => c <= c + d;
      end case;
    end if;
  end process;
  q <= c xor unsigned(g(to_integer(a)));
end architecture;
