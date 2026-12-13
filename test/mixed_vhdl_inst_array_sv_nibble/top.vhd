-- VHDL wrapper: an ARRAY of one-nibble instances of the SV core (N
-- overridden to 1), whose outputs are re-assembled into the full buses.
library ieee;
use ieee.std_logic_1164.all;

entity mixed_vhdl_inst_array_sv_nibble is
  port (x   : in  std_logic_vector(23 downto 0);
        y   : out std_logic_vector(23 downto 0);
        sat : out std_logic_vector(5 downto 0));
end entity;

architecture rtl of mixed_vhdl_inst_array_sv_nibble is
  component nibinc_core is
    generic (N : natural := 4);
    port (x   : in  std_logic_vector(4*N-1 downto 0);
          y   : out std_logic_vector(4*N-1 downto 0);
          sat : out std_logic_vector(N-1 downto 0));
  end component;
  type nib_arr is array (0 to 5) of std_logic_vector(3 downto 0);
  signal yn : nib_arr;
begin
  g : for i in 0 to 5 generate
    u : nibinc_core generic map (N => 1)
      port map (x => x(4*i+3 downto 4*i), y => yn(i), sat(0) => sat(i));
  end generate;
  g_out : for i in yn'range generate
    y(4*i+3 downto 4*i) <= yn(i);
  end generate;
end architecture;
