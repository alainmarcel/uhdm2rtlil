-- VHDL wrapper: the SV core is instantiated twice on the same input; the
-- first result is XORed with the second and XORed with it again, which is
-- the first result whatever the second one is -- a pass-through.
library ieee;
use ieee.std_logic_1164.all;

entity mixed_vhdl_xor_twice_sv_popcnt is
  port (v   : in  std_logic_vector(11 downto 0);
        cnt : out std_logic_vector(3 downto 0);
        par : out std_logic);
end entity;

architecture rtl of mixed_vhdl_xor_twice_sv_popcnt is
  component popcnt_core is
    port (v   : in  std_logic_vector(11 downto 0);
          cnt : out std_logic_vector(3 downto 0);
          par : out std_logic);
  end component;
  signal c1, c2, cx : std_logic_vector(3 downto 0);
  signal p1, p2, px : std_logic;
begin
  u1 : popcnt_core port map (v => v, cnt => c1, par => p1);
  u2 : popcnt_core port map (v => v, cnt => c2, par => p2);
  cx  <= c1 xor c2;
  px  <= p1 xor p2;
  cnt <= cx xor c2;
  par <= px xor p2;
end architecture;
