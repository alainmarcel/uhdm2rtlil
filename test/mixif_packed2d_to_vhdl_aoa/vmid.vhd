-- A VHDL entity whose input is an ARRAY OF std_logic_vector (3 downto 0).
library ieee;
use ieee.std_logic_1164.all;
package aoa_pkg is
  type bytes_t is array (natural range <>) of std_logic_vector(7 downto 0);
end package;

library ieee;
use ieee.std_logic_1164.all;
use work.aoa_pkg.all;
entity aoa_mid is
  port (sel : in std_logic_vector(1 downto 0);
        d   : in bytes_t(3 downto 0);
        y, z : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of aoa_mid is
begin
  u : entity work.pick_core
    port map (sel => sel, d0 => d(0), d1 => d(1), d2 => d(2), d3 => d(3),
              y => y, z => z);
end architecture;
