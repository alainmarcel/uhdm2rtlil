library ieee;
use ieee.std_logic_1164.all;
-- The VHDL level: instantiates the SV leaf.
entity vup is
  port (a : in  std_logic_vector(7 downto 0);
        y : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of vup is
  component up_sv is
  port (a : in  std_logic_vector(7 downto 0);
        y : out std_logic_vector(7 downto 0));
  end component;
begin
  u_s : up_sv port map (a => a, y => y);
end architecture;
