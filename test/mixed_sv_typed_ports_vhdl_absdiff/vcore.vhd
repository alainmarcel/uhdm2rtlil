-- The VHDL core: |a - b| with ports typed unsigned and std_ulogic, and a
-- flag for a < b.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity absdiff_core is
  port (a, b : in  unsigned(6 downto 0);
        inv  : in  std_ulogic;
        d    : out unsigned(6 downto 0);
        lt   : out std_ulogic);
end entity;

architecture rtl of absdiff_core is
  signal less : std_ulogic;
begin
  less <= '1' when a < b else '0';
  d    <= b - a when less = '1' else a - b;
  lt   <= less xor inv;
end architecture;
