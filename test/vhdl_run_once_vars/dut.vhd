-- A process that ends in its only `wait;` runs once (an initial), and
-- read_uhdm evaluates it with its interpreter.  Three things it got wrong:
--   * a variable's declaration initializer (x := 3) was dropped: 0;
--   * a for loop's range is fixed on entry (LRM 10.10): `n := 3` inside the
--     loop does not shorten `for i in 1 to n`, which runs 6 times;
--   * a call over the process's variables (to_unsigned(count + x, 8)) read
--     them as unknown signals and folded to nothing.
-- k = count + x = 6 + 3 * 2**6 = 198, the value `ghdl -r` gives.  GHDL's
-- synthesis rejects a run-once process, so its simulator is the reference.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl_run_once_vars is
  port (a : in unsigned(7 downto 0); y : out unsigned(7 downto 0));
end entity;

architecture rtl of vhdl_run_once_vars is
  signal k : unsigned(7 downto 0);
begin
  main: process is
    variable n, count : natural := 0;
    variable x : natural := 3;
  begin
    n := 6;
    for i in 1 to n loop
      n := 3;
      count := count + 1;
      x := x * 2;
    end loop;
    k <= to_unsigned(count + x, 8);
    wait;
  end process;
  y <= a + k;
end architecture;
