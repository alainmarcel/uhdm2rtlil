-- A VHDL entity whose input is a true 2-D array of std_logic
-- (0 to 3, 7 downto 0), not an array of arrays.
library ieee;
use ieee.std_logic_1164.all;
package m2_pkg is
  type mat_t is array (0 to 3, 7 downto 0) of std_logic;
end package;

library ieee;
use ieee.std_logic_1164.all;
use work.m2_pkg.all;
entity m2_mid is
  port (sel : in std_logic_vector(1 downto 0);
        d   : in mat_t;
        y, z : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of m2_mid is
  type bytes_t is array (0 to 3) of std_logic_vector(7 downto 0);
  signal b : bytes_t;
begin
  rows : for r in 0 to 3 generate
    cols : for c in 7 downto 0 generate
      b(r)(c) <= d(r, c);
    end generate;
  end generate;
  u : entity work.pick_core
    port map (sel => sel, d0 => b(0), d1 => b(1), d2 => b(2), d3 => b(3),
              y => y, z => z);
end architecture;
