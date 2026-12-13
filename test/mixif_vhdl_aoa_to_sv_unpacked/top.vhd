-- VHDL drives an SV unpacked array port d [4] with an array (0 to 3) of
-- std_logic_vector: element 0 (left) to element 0 (left).
library ieee;
use ieee.std_logic_1164.all;
package aoa_pkg is
  type bytes_t is array (natural range <>) of std_logic_vector(7 downto 0);
end package;

library ieee;
use ieee.std_logic_1164.all;
use work.aoa_pkg.all;
entity mixif_vhdl_aoa_to_sv_unpacked is
  port (sel            : in  std_logic_vector(1 downto 0);
        d0, d1, d2, d3 : in  std_logic_vector(7 downto 0);
        y, z           : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of mixif_vhdl_aoa_to_sv_unpacked is
  component arr_mid is
    port (sel  : in  std_logic_vector(1 downto 0);
          d    : in  bytes_t(0 to 3);
          y, z : out std_logic_vector(7 downto 0));
  end component;
  signal d : bytes_t(0 to 3);
begin
  d <= (d0, d1, d2, d3);
  u : arr_mid port map (sel => sel, d => d, y => y, z => z);
end architecture;
