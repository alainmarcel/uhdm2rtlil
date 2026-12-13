-- VHDL wrapper: an intermediate entity has SIGNED / UNSIGNED ports; the
-- top converts in the actuals, the intermediate entity converts back in
-- the core's actuals, and the outputs use FORMAL-side type conversions
-- (`std_logic_vector(y) => ys`).
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity clamp_mid is
  port (xs      : in  signed(7 downto 0);
        limu    : in  unsigned(7 downto 0);
        ys      : out signed(7 downto 0);
        clipped : out std_logic);
end entity;

architecture rtl of clamp_mid is
  component clamp_core is
    port (x, lim  : in  std_logic_vector(7 downto 0);
          y       : out std_logic_vector(7 downto 0);
          clipped : out std_logic);
  end component;
begin
  u : clamp_core
    port map (x => std_logic_vector(xs), lim => std_logic_vector(limu),
              signed(y) => ys, clipped => clipped);
end architecture;

library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity mixed_vhdl_unsigned_ports_sv_cmpsel is
  port (x, lim  : in  std_logic_vector(7 downto 0);
        y       : out std_logic_vector(7 downto 0);
        clipped : out std_logic);
end entity;

architecture rtl of mixed_vhdl_unsigned_ports_sv_cmpsel is
begin
  u : entity work.clamp_mid
    port map (xs => signed(x), limu => unsigned(lim),
              std_logic_vector(ys) => y, clipped => clipped);
end architecture;
