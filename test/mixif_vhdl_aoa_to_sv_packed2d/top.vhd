-- VHDL drives an SV packed [3:0][7:0] port with an array (3 downto 0) of
-- std_logic_vector(7 downto 0).
library ieee;
use ieee.std_logic_1164.all;
package aoa_pkg is
  type bytes_t is array (natural range <>) of std_logic_vector(7 downto 0);
end package;

library ieee;
use ieee.std_logic_1164.all;
use work.aoa_pkg.all;
entity mixif_vhdl_aoa_to_sv_packed2d is
  port (sel            : in  std_logic_vector(1 downto 0);
        d0, d1, d2, d3 : in  std_logic_vector(7 downto 0);
        y, z           : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of mixif_vhdl_aoa_to_sv_packed2d is
  component pk_mid is
    port (sel  : in  std_logic_vector(1 downto 0);
          d    : in  bytes_t(3 downto 0);
          y, z : out std_logic_vector(7 downto 0));
  end component;
  signal d : bytes_t(3 downto 0);
begin
  d(0) <= d0;
  d(1) <= d1;
  d(2) <= d2;
  d(3) <= d3;
  u : pk_mid port map (sel => sel, d => d, y => y, z => z);
end architecture;
