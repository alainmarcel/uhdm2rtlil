-- VHDL wrapper: each input reaches the SV core as rev(rev(x)) written in
-- the port map (a function call actual), and the output is reversed into a
-- signal and reversed back.
library ieee;
use ieee.std_logic_1164.all;
use work.rev_pkg.all;

entity mixed_vhdl_function_rev_sv_crc is
  port (crc_in, data : in  std_logic_vector(7 downto 0);
        crc_out      : out std_logic_vector(7 downto 0));
end entity;

architecture rtl of mixed_vhdl_function_rev_sv_crc is
  component crc8_core is
    port (crc_in, data : in  std_logic_vector(7 downto 0);
          crc_out      : out std_logic_vector(7 downto 0));
  end component;
  signal co, cr : std_logic_vector(7 downto 0);
begin
  u : crc8_core port map (crc_in => rev(rev(crc_in)), data => rev(rev(data)),
                          crc_out => co);
  cr <= rev(co);
  crc_out <= rev(cr);
end architecture;
