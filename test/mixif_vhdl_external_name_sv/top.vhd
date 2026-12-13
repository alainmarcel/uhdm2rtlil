-- VHDL reads an internal signal of an SV instance through a VHDL-2008
-- EXTERNAL NAME (<< signal .top.u.t : ... >>).
library ieee;
use ieee.std_logic_1164.all;
entity mixif_vhdl_external_name_sv is
  port (a, b : in  std_logic_vector(7 downto 0);
        y, t : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of mixif_vhdl_external_name_sv is
  component hcore_sv is
    port (a, b : in  std_logic_vector(7 downto 0);
          y    : out std_logic_vector(7 downto 0));
  end component;
begin
  u : hcore_sv port map (a => a, b => b, y => y);
  t <= << signal .mixif_vhdl_external_name_sv.u.t : std_logic_vector(7 downto 0) >>;
end architecture;
