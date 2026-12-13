-- VHDL wrapper: a VHDL-2008 case-generate on a generic selects how the
-- operands reach the SV core (copied, or reversed and reversed back by a
-- pair of for-generates); the generic is set by the top to pick the
-- reversing alternative.
library ieee;
use ieee.std_logic_1164.all;

entity minmax_mid is
  generic (MODE : natural := 0; W : natural := 4);
  port (a, b       : in  std_logic_vector(W-1 downto 0);
        mn, mx, ad : out std_logic_vector(W-1 downto 0));
end entity;

architecture rtl of minmax_mid is
  component minmax_core is
    generic (W : natural := 8);
    port (a, b       : in  std_logic_vector(W-1 downto 0);
          mn, mx, ad : out std_logic_vector(W-1 downto 0));
  end component;
  signal ai, bi, ar, br : std_logic_vector(W-1 downto 0);
begin
  g : case MODE generate
    when m_copy : 0 =>
      ai <= a; bi <= b;
    when m_rev : 1 | 2 =>
      g1 : for i in 0 to W-1 generate
        ar(i) <= a(W-1-i);
        br(W-1-i) <= b(i);
      end generate;
      g2 : for i in 0 to W-1 generate
        ai(W-1-i) <= ar(i);
        bi(i) <= br(W-1-i);
      end generate;
    when others =>
      ai <= not a; bi <= not b;
  end generate;
  u : minmax_core generic map (W => W)
    port map (a => ai, b => bi, mn => mn, mx => mx, ad => ad);
end architecture;

library ieee;
use ieee.std_logic_1164.all;

entity mixed_vhdl_case_gen_sv_minmax is
  port (a, b       : in  std_logic_vector(7 downto 0);
        mn, mx, ad : out std_logic_vector(7 downto 0));
end entity;

architecture rtl of mixed_vhdl_case_gen_sv_minmax is
begin
  u : entity work.minmax_mid generic map (MODE => 2, W => 8)
    port map (a => a, b => b, mn => mn, mx => mx, ad => ad);
end architecture;
