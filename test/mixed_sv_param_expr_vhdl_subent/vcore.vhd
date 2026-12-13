-- The VHDL core: per-lane absolute values computed by a sub-entity
-- instantiated in a for-generate.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity abs_lane is
  generic (LW : natural := 4);
  port (x : in  std_logic_vector(LW-1 downto 0);
        y : out std_logic_vector(LW-1 downto 0));
end entity;

architecture rtl of abs_lane is
begin
  y <= std_logic_vector(abs(signed(x)));
end architecture;

library ieee;
use ieee.std_logic_1164.all;

entity absv_core is
  generic (LANES : natural := 2; LW : natural := 4);
  port (v : in  std_logic_vector(LANES*LW-1 downto 0);
        a : out std_logic_vector(LANES*LW-1 downto 0));
end entity;

architecture rtl of absv_core is
begin
  g : for i in 0 to LANES-1 generate
    u : entity work.abs_lane generic map (LW => LW)
      port map (x => v((i+1)*LW-1 downto i*LW), y => a((i+1)*LW-1 downto i*LW));
  end generate;
end architecture;
