-- VHDL instantiates (direct entity instantiation) the flat-port SV shim
-- whose inside connects two modules through interface MODPORTS.
library ieee;
use ieee.std_logic_1164.all;
entity mixif_modport_flat_shim is
  port (op   : in  std_logic_vector(1 downto 0);
        a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of mixif_modport_flat_shim is
begin
  u : entity work.rr_flat port map (op => op, a => a, b => b, y => y);
end architecture;
