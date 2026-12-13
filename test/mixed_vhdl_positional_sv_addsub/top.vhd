-- VHDL wrapper: generics and ports of the SV core bound by POSITION, via an
-- intermediate entity whose own ports are also mapped positionally; the
-- core's second generic is overridden and restored to its default.
library ieee;
use ieee.std_logic_1164.all;

entity addsub_mid is
  generic (N : positive := 4; INV : std_logic := '1');
  port (a, b : in std_logic_vector(N-1 downto 0);
        sub  : in std_logic;
        r    : out std_logic_vector(N-1 downto 0);
        ovf  : out std_logic);
end entity;

architecture rtl of addsub_mid is
  component addsub_core is
    generic (W : natural := 8; SUB_DEFAULT : std_logic := '0');
    port (a, b : in std_logic_vector(W-1 downto 0);
          sub  : in std_logic;
          r    : out std_logic_vector(W-1 downto 0);
          ovf  : out std_logic);
  end component;
begin
  u : addsub_core generic map (N, INV) port map (a, b, sub, r, ovf);
end architecture;

library ieee;
use ieee.std_logic_1164.all;

entity mixed_vhdl_positional_sv_addsub is
  port (a, b : in  std_logic_vector(9 downto 0);
        sub  : in  std_logic;
        r    : out std_logic_vector(9 downto 0);
        ovf  : out std_logic);
end entity;

architecture rtl of mixed_vhdl_positional_sv_addsub is
begin
  u : entity work.addsub_mid generic map (10, '0') port map (a, b, sub, r, ovf);
end architecture;
