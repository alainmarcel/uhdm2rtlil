-- VHDL USES the SV package (use work.sv_cfg_pkg.all; Questa -mixedsvvh
-- style) to size its own ports.
library ieee;
use ieee.std_logic_1164.all;
use work.sv_cfg_pkg.all;
entity mixif_sv_pkg_in_vhdl is
  port (a, b : in  std_logic_vector(DW - 1 downto 0);
        y    : out std_logic_vector(DW - 1 downto 0));
end entity;
architecture rtl of mixif_sv_pkg_in_vhdl is
  component kadd_sv is
    port (a, b : in  std_logic_vector(DW - 1 downto 0);
          y    : out std_logic_vector(DW - 1 downto 0));
  end component;
begin
  u : kadd_sv port map (a => a, b => b, y => y);
end architecture;
