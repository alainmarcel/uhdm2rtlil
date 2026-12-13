-- VHDL-2008 matching ordering operators ?< ?<= ?> ?>= on unsigned
-- operands (numeric_std), each a std_ulogic result.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl08_match_ordering is
  port (a, b : in  std_logic_vector(3 downto 0);
        lt, le, gt, ge : out std_logic);
end entity;

architecture rtl of vhdl08_match_ordering is
  signal ua, ub : unsigned(3 downto 0);
begin
  ua <= unsigned(a);
  ub <= unsigned(b);
  lt <= ua ?< ub;
  le <= ua ?<= ub;
  gt <= ua ?> ub;
  ge <= ua ?>= ub;
end architecture;
