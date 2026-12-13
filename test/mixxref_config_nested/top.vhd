-- A NESTED configuration: from the top it descends into the VHDL level
-- u_m and binds that level's component instance u_s to the SV module
-- lf_sv with W => 7 -- an override two levels below the configuration.
library ieee;
use ieee.std_logic_1164.all;
entity cmid is
  port (a : in  std_logic_vector(7 downto 0);
        y : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of cmid is
  component leaf_c is
  port (a : in  std_logic_vector(7 downto 0);
        y : out std_logic_vector(7 downto 0));
  end component;
begin
  u_s : leaf_c port map (a => a, y => y);
end architecture;

library ieee;
use ieee.std_logic_1164.all;
entity mixxref_config_nested is
  port (a : in  std_logic_vector(7 downto 0);
        y : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of mixxref_config_nested is
  component mid_c is
  port (a : in  std_logic_vector(7 downto 0);
        y : out std_logic_vector(7 downto 0));
  end component;
begin
  u_m : mid_c port map (a => a, y => y);
end architecture;

configuration mixxref_config_nested_cfg of mixxref_config_nested is
  for rtl
    for u_m : mid_c
      use entity work.cmid;
      for rtl
        for u_s : leaf_c
          use entity work.lf_sv generic map (W => 7);
        end for;
      end for;
    end for;
  end for;
end configuration;
