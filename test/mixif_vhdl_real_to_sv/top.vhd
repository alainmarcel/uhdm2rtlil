-- A VHDL real value drives an SV real parameter.
library ieee;
use ieee.std_logic_1164.all;
entity mixif_vhdl_real_to_sv is
  port (a : in  std_logic_vector(7 downto 0);
        y : out std_logic_vector(11 downto 0));
end entity;
architecture rtl of mixif_vhdl_real_to_sv is
  constant G : real := 3.25;
  component gain_sv is
    generic (GAIN : real);
    port (a : in  std_logic_vector(7 downto 0);
          y : out std_logic_vector(11 downto 0));
  end component;
begin
  u : gain_sv generic map (GAIN => G) port map (a => a, y => y);
end architecture;
