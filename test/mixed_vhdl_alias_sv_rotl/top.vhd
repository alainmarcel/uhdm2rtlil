-- VHDL wrapper: object ALIASES with ascending ranges view the input and the
-- core's result, and positional copies through them give the same bits
-- back; the shift amount goes through an alias of a slice.
library ieee;
use ieee.std_logic_1164.all;

entity mixed_vhdl_alias_sv_rotl is
  port (x  : in  std_logic_vector(7 downto 0);
        n  : in  std_logic_vector(2 downto 0);
        y  : out std_logic_vector(7 downto 0);
        lz : out std_logic_vector(3 downto 0));
end entity;

architecture rtl of mixed_vhdl_alias_sv_rotl is
  component rotl_core is
    port (x  : in  std_logic_vector(7 downto 0);
          n  : in  std_logic_vector(2 downto 0);
          y  : out std_logic_vector(7 downto 0);
          lz : out std_logic_vector(3 downto 0));
  end component;
  signal nx   : std_logic_vector(10 downto 0);
  alias  xa   : std_logic_vector(0 to 7) is x;
  alias  na   : std_logic_vector(2 downto 0) is nx(9 downto 7);
  signal xd   : std_logic_vector(7 downto 0);
  signal yc   : std_logic_vector(7 downto 0);
  alias  ya   : std_logic_vector(1 to 8) is yc;
begin
  xd <= xa;
  nx <= '0' & n & "0000000";
  u : rotl_core port map (x => xd, n => na, y => yc, lz => lz);
  y <= ya;
end architecture;
