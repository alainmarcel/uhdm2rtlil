-- A VHDL CONFIGURATION binds a component (no generics) to the SV module
-- lf_sv AND sets its parameter: use entity work.lf_sv generic map (W => 6).
library ieee;
use ieee.std_logic_1164.all;
entity mixxref_config_generic_map is
  port (a : in  std_logic_vector(7 downto 0);
        y : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of mixxref_config_generic_map is
  component leaf_c is
  port (a : in  std_logic_vector(7 downto 0);
        y : out std_logic_vector(7 downto 0));
  end component;
begin
  u_s : leaf_c port map (a => a, y => y);
end architecture;

configuration mixxref_config_generic_map_cfg of mixxref_config_generic_map is
  for rtl
    for u_s : leaf_c
      use entity work.lf_sv generic map (W => 6);
    end for;
  end for;
end configuration;
