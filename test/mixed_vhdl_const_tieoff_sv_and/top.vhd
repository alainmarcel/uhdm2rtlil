-- VHDL wrapper: both inputs are XORed with a package constant and XORed
-- with it again before the SV core (a tie-off that cancels); the output
-- bus is XORed with the constant on the way to a signal and back.
library ieee;
use ieee.std_logic_1164.all;
use work.key_pkg.all;

entity mixed_vhdl_const_tieoff_sv_and is
  port (v, m             : in  std_logic_vector(9 downto 0);
        o                : out std_logic_vector(9 downto 0);
        all_set, any_set : out std_logic);
end entity;

architecture rtl of mixed_vhdl_const_tieoff_sv_and is
  component mask_core is
    port (v, m             : in  std_logic_vector(9 downto 0);
          o                : out std_logic_vector(9 downto 0);
          all_set, any_set : out std_logic);
  end component;
  signal vs, ms, os, oc : std_logic_vector(9 downto 0);
begin
  vs <= v xor KEY;
  ms <= m xor not KEY;
  u : mask_core port map (v => vs xor KEY, m => ms xor not KEY, o => oc,
                          all_set => all_set, any_set => any_set);
  os <= oc xor KEY;
  o  <= os xor KEY;
end architecture;
