-- VHDL wrapper: each operand is rebuilt nibble by nibble by a for-generate
-- whose body is an if-generate (even nibbles copied, odd nibbles inverted
-- twice), and the generic W is restated at the default the SV core has.
library ieee;
use ieee.std_logic_1164.all;

entity mixed_vhdl_ifgen_slices_sv_cmp is
  port (a, b       : in  std_logic_vector(11 downto 0);
        lt, eq, gt : out std_logic;
        mx         : out std_logic_vector(11 downto 0));
end entity;

architecture rtl of mixed_vhdl_ifgen_slices_sv_cmp is
  component cmp_core is
    generic (W : natural := 8);
    port (a, b       : in  std_logic_vector(W-1 downto 0);
          lt, eq, gt : out std_logic;
          mx         : out std_logic_vector(W-1 downto 0));
  end component;
  signal ai, bi, at, bt : std_logic_vector(11 downto 0);
begin
  g : for k in 0 to 2 generate
    g_even : if k mod 2 = 0 generate
      at(4*k+3 downto 4*k) <= a(4*k+3 downto 4*k);
      bt(4*k+3 downto 4*k) <= b(4*k+3 downto 4*k);
    else generate
      ai(4*k+3 downto 4*k) <= not a(4*k+3 downto 4*k);
      bi(4*k+3 downto 4*k) <= not b(4*k+3 downto 4*k);
      at(4*k+3 downto 4*k) <= not ai(4*k+3 downto 4*k);
      bt(4*k+3 downto 4*k) <= not bi(4*k+3 downto 4*k);
    end generate;
  end generate;
  u : cmp_core generic map (W => 12)
    port map (a => at, b => bt, lt => lt, eq => eq, gt => gt, mx => mx);
end architecture;
