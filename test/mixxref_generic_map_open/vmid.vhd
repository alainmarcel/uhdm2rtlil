-- The VHDL level maps W => open (the SV module's own default, 5, applies)
-- and K => 3.
library ieee;
use ieee.std_logic_1164.all;
entity vopen is
  port (a : in  std_logic_vector(7 downto 0);
        y : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of vopen is
  component lf2_sv is
    generic (W : integer := 5; K : integer := 1);
    port (a : in  std_logic_vector(7 downto 0);
          y : out std_logic_vector(7 downto 0));
  end component;
begin
  u_s : lf2_sv generic map (W => open, K => 3) port map (a => a, y => y);
end architecture;
