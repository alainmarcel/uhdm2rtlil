-- VHDL `and` / `or` on boolean short-circuit (LRM 9.2.2): once the left
-- operand decides, the right one is not evaluated.  Here it is a constant
-- function whose evaluation would take 2**40 iterations, so a reader that
-- folds it anyway never finishes.  The left operand is a boolean GENERIC,
-- which read_uhdm held as a 32-bit integer: `not FAST` came out as
-- 32'hfffffffe (true for either value of FAST) and the bare `if not FAST`
-- below took the wrong branch.
library ieee;
use ieee.std_logic_1164.all;

entity vhdl_short_circuit is
  generic (FAST : boolean := true);
  port (a, b : in  std_logic_vector(3 downto 0);
        sel  : in  std_logic;
        y, z, w : out std_logic_vector(3 downto 0));
end entity;

architecture rtl of vhdl_short_circuit is
  function slow return boolean is
    variable acc : integer := 0;
  begin
    for i in 0 to 2**20 loop
      for j in 0 to 2**20 loop
        acc := (acc + i + j) mod 7;
      end loop;
    end loop;
    return acc = 3;
  end function;
begin
  process (all) begin
    if FAST or slow then
      y <= a;
    else
      y <= b;
    end if;
    if (not FAST) and slow then
      z <= a and b;
    elsif sel = '1' then
      z <= a xor b;
    else
      z <= a or b;
    end if;
    if not FAST then
      w <= a;
    else
      w <= b;
    end if;
  end process;
end architecture;
