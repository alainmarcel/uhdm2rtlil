-- A VHDL CONFIGURATION binds the component instance to an SV module whose
-- name differs from the component's (the default binding would look for
-- an entity named alu_comp, which does not exist).
library ieee;
use ieee.std_logic_1164.all;
entity mixif_config_binds_sv is
  port (op   : in  std_logic_vector(1 downto 0);
        a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of mixif_config_binds_sv is
  component alu_comp is
    port (op   : in  std_logic_vector(1 downto 0);
        a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
  end component;
begin
  u : alu_comp port map (op => op, a => a, b => b, y => y);
end architecture;

configuration mixif_config_binds_sv_cfg of mixif_config_binds_sv is
  for rtl
    for u : alu_comp
      use entity work.alu_sv;
    end for;
  end for;
end configuration;
