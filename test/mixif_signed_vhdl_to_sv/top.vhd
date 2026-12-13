-- VHDL numeric_std SIGNED signals bind to SV `logic signed` ports.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
entity mixif_signed_vhdl_to_sv is
  port (a, b, c : in  std_logic_vector(7 downto 0);
        p       : out std_logic_vector(15 downto 0);
        lt      : out std_logic);
end entity;
architecture rtl of mixif_signed_vhdl_to_sv is
  component smac_mid is
    port (a, b, c : in  signed(7 downto 0);
          p       : out signed(15 downto 0);
          lt      : out std_logic);
  end component;
  signal sp : signed(15 downto 0);
begin
  u : smac_mid port map (a => signed(a), b => signed(b), c => signed(c),
                         p => sp, lt => lt);
  p <= std_logic_vector(sp);
end architecture;
