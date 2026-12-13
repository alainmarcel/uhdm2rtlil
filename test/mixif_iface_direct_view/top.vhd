-- The DIRECT form: VHDL instantiates the SV module whose port is an
-- interface, binding a VHDL-2019 record with a MODE VIEW to it (the
-- VHDL-2019 counterpart of an interface + modport).  Most tools forbid
-- binding an SV interface port from VHDL; mixif_iface_flat_shim is the
-- workaround.  The reference is the shim (alu_flat), which computes the
-- same function.
library ieee;
use ieee.std_logic_1164.all;
package alu_if_pkg is
  type alu_if is record
    op : std_logic_vector(1 downto 0);
    a  : std_logic_vector(7 downto 0);
    b  : std_logic_vector(7 downto 0);
    y  : std_logic_vector(7 downto 0);
  end record;
  view alu_view of alu_if is
    op, a, b : in;
    y        : out;
  end view;
end package;

library ieee;
use ieee.std_logic_1164.all;
use work.alu_if_pkg.all;
entity mixif_iface_direct_view is
  port (op   : in  std_logic_vector(1 downto 0);
        a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of mixif_iface_direct_view is
  component alu_ifc is
    port (m : view alu_view);
  end component;
  signal m : alu_if;
begin
  m.op <= op;
  m.a  <= a;
  m.b  <= b;
  y    <= m.y;
  u : alu_ifc port map (m => m);
end architecture;
