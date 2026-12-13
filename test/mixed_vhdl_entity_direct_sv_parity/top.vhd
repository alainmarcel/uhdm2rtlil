-- VHDL wrapper: the SV module is instantiated DIRECTLY as an entity
-- (`entity work.par_core`, no component declaration), and the data bus is
-- handed over byte by byte through an array of bytes and a generate.
library ieee;
use ieee.std_logic_1164.all;

entity mixed_vhdl_entity_direct_sv_parity is
  port (d     : in  std_logic_vector(23 downto 0);
        exp_p : in  std_logic_vector(2 downto 0);
        p     : out std_logic_vector(2 downto 0);
        all_p : out std_logic;
        err   : out std_logic);
end entity;

architecture rtl of mixed_vhdl_entity_direct_sv_parity is
  type bytes_t is array (natural range <>) of std_logic_vector(7 downto 0);
  signal by : bytes_t(0 to 2);
  signal dd : std_logic_vector(23 downto 0);
begin
  g_split : for i in by'range generate
    by(i) <= d(8*i+7 downto 8*i);
    dd(8*i+7 downto 8*i) <= by(i);
  end generate;
  u : entity work.par_core
    port map (d => dd, exp_p => exp_p, p => p, all_p => all_p, err => err);
end architecture;
