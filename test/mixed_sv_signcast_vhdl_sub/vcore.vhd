-- The VHDL core: a signed subtractor with an overflow flag; ports typed
-- signed.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity ssub_core is
  port (a, b : in  signed(7 downto 0);
        d    : out signed(7 downto 0);
        ov   : out std_logic);
end entity;

architecture rtl of ssub_core is
  signal t : signed(8 downto 0);
begin
  t  <= resize(a, 9) - resize(b, 9);
  d  <= t(7 downto 0);
  ov <= t(8) xor t(7);
end architecture;
