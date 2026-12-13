-- VHDL instantiates a shim that hides an SV INTERFACE ARRAY.
library ieee;
use ieee.std_logic_1164.all;
entity mixif_iface_array_shim is
  port (a, b : in  std_logic_vector(31 downto 0);
        s    : out std_logic_vector(31 downto 0));
end entity;
architecture rtl of mixif_iface_array_shim is
  component lanes_flat is
    port (a, b : in  std_logic_vector(31 downto 0);
          s    : out std_logic_vector(31 downto 0));
  end component;
begin
  u : lanes_flat port map (a, b, s);
end architecture;
