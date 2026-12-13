-- A VHDL std_logic_vector value (a hex bit-string literal) drives an SV
-- logic [7:0] parameter.
library ieee;
use ieee.std_logic_1164.all;
entity mixif_vhdl_slv_to_sv_param is
  port (a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of mixif_vhdl_slv_to_sv_param is
  component key_sv is
    generic (KEY : std_logic_vector(7 downto 0));
    port (a, b : in  std_logic_vector(7 downto 0);
          y    : out std_logic_vector(7 downto 0));
  end component;
begin
  u : key_sv generic map (KEY => x"5A") port map (a => a, b => b, y => y);
end architecture;
