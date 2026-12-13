-- VHDL wrapper: sel is converted to an integer, carried on an integer
-- port of an intermediate entity, and converted back with to_unsigned;
-- the encoded output makes the same round trip outwards.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity dec_mid is
  port (sel_i  : in  integer range 0 to 7;
        en     : in  std_logic;
        onehot : out std_logic_vector(7 downto 0);
        back_i : out integer range 0 to 7);
end entity;

architecture rtl of dec_mid is
  component dec_core is
    port (sel    : in  std_logic_vector(2 downto 0);
          en     : in  std_logic;
          onehot : out std_logic_vector(7 downto 0);
          back   : out std_logic_vector(2 downto 0));
  end component;
  signal b : std_logic_vector(2 downto 0);
begin
  u : dec_core port map (sel => std_logic_vector(to_unsigned(sel_i, 3)),
                         en => en, onehot => onehot, back => b);
  back_i <= to_integer(unsigned(b));
end architecture;

library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity mixed_vhdl_int_roundtrip_sv_dec is
  port (sel    : in  std_logic_vector(2 downto 0);
        en     : in  std_logic;
        onehot : out std_logic_vector(7 downto 0);
        back   : out std_logic_vector(2 downto 0));
end entity;

architecture rtl of mixed_vhdl_int_roundtrip_sv_dec is
  signal bi : integer range 0 to 7;
begin
  u : entity work.dec_mid
    port map (sel_i => to_integer(unsigned(sel)), en => en,
              onehot => onehot, back_i => bi);
  back <= std_logic_vector(to_unsigned(bi, 3));
end architecture;
