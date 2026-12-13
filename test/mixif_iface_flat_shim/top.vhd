-- VHDL cannot declare a port of an SV interface type, so it instantiates
-- the flat-port SV shim (alu_flat) as a component.
library ieee;
use ieee.std_logic_1164.all;
entity mixif_iface_flat_shim is
  port (op   : in  std_logic_vector(1 downto 0);
        a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of mixif_iface_flat_shim is
  component alu_flat is
    port (op   : in  std_logic_vector(1 downto 0);
        a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
  end component;
begin
  u : alu_flat port map (op => op, a => a, b => b, y => y);
end architecture;
