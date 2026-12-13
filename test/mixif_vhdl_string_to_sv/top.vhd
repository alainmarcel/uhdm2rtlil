-- A VHDL string generic value drives an SV string parameter.
library ieee;
use ieee.std_logic_1164.all;
entity mixif_vhdl_string_to_sv is
  port (a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of mixif_vhdl_string_to_sv is
  component str_sv is
    generic (MODE : string);
    port (a, b : in  std_logic_vector(7 downto 0);
          y    : out std_logic_vector(7 downto 0));
  end component;
begin
  u : str_sv generic map (MODE => "SUB") port map (a => a, b => b, y => y);
end architecture;
