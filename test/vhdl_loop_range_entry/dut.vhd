-- A VHDL for-loop range is evaluated ONCE, on entry (LRM 10.10): writing
-- the bound's variable inside the body does not change the trip count.
-- The unroller read the bound as the raw variable instead of its in-flight
-- value, saw a runtime bound, and unrolled to the variable's width cap
-- (nvc regress for4: 1025 cells and a `check` that never finished).
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl_loop_range_entry is
  port (a : in  unsigned(3 downto 0);
        y : out unsigned(6 downto 0));
end entity;

architecture rtl of vhdl_loop_range_entry is
begin
  process (all)
    variable n   : natural;
    variable acc : unsigned(6 downto 0);
  begin
    n   := 5;
    acc := (others => '0');
    for i in 1 to n loop
      n   := 3;                 -- does not affect the trip count
      acc := acc + a;
    end loop;
    y <= acc;                   -- 5 * a
  end process;
end architecture;
