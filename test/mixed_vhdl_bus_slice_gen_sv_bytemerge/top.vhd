-- VHDL wrapper: the buses are rebuilt slice by slice by a generate that
-- walks the byte lanes in DESCENDING order through ascending-index arrays
-- of bytes; the core's generic is overridden from its default of 4 to 3.
library ieee;
use ieee.std_logic_1164.all;

entity mixed_vhdl_bus_slice_gen_sv_bytemerge is
  port (old_d, new_d : in  std_logic_vector(23 downto 0);
        be           : in  std_logic_vector(2 downto 0);
        q            : out std_logic_vector(23 downto 0);
        chg          : out std_logic);
end entity;

architecture rtl of mixed_vhdl_bus_slice_gen_sv_bytemerge is
  component merge_core is
    generic (NB : natural := 4);
    port (old_d, new_d : in  std_logic_vector(8*NB-1 downto 0);
          be           : in  std_logic_vector(NB-1 downto 0);
          q            : out std_logic_vector(8*NB-1 downto 0);
          chg          : out std_logic);
  end component;
  type lanes_t is array (0 to 2) of std_logic_vector(7 downto 0);
  signal lo, ln, lq : lanes_t;
  signal od, nd, qq : std_logic_vector(23 downto 0);
begin
  g_in : for i in 2 downto 0 generate
    lo(2 - i) <= old_d(8*i+7 downto 8*i);
    ln(2 - i) <= new_d(8*i+7 downto 8*i);
    od(8*i+7 downto 8*i) <= lo(2 - i);
    nd(8*i+7 downto 8*i) <= ln(2 - i);
    lq(i) <= qq(8*i+7 downto 8*i);
    q(8*i+7 downto 8*i) <= lq(i);
  end generate;
  u : merge_core generic map (NB => 3)
    port map (old_d => od, new_d => nd, be => be, q => qq, chg => chg);
end architecture;
