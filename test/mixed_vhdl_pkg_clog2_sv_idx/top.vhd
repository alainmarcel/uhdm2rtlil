-- VHDL wrapper: the port widths come from a package function (a deferred
-- constant), the core's generic from the package constant.
library ieee;
use ieee.std_logic_1164.all;
use work.size_pkg.all;

entity mixed_vhdl_pkg_clog2_sv_idx is
  port (v    : in  std_logic_vector(NBITS-1 downto 0);
        idx  : out std_logic_vector(IDXW-1 downto 0);
        none : out std_logic);
end entity;

architecture rtl of mixed_vhdl_pkg_clog2_sv_idx is
  component hibit_core is
    generic (N : natural := 8);
    port (v    : in  std_logic_vector(N-1 downto 0);
          idx  : out std_logic_vector(clog2(N)-1 downto 0);
          none : out std_logic);
  end component;
begin
  u : hibit_core generic map (N => NBITS) port map (v => v, idx => idx, none => none);
end architecture;
