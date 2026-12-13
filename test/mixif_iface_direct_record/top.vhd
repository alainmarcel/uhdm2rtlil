-- The DIRECT form without VHDL-2019: VHDL instantiates the SV module whose
-- port is an interface, by direct entity instantiation, associating each
-- interface member individually (m.op => op, ...).  Most tools forbid
-- binding an SV interface port from VHDL; mixif_iface_flat_shim is the
-- workaround.  The reference is the shim (alu_flat), which computes the
-- same function.
library ieee;
use ieee.std_logic_1164.all;
entity mixif_iface_direct_record is
  port (op   : in  std_logic_vector(1 downto 0);
        a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of mixif_iface_direct_record is
begin
  u : entity work.alu_ifc
    port map (m.op => op, m.a => a, m.b => b, m.y => y);
end architecture;
