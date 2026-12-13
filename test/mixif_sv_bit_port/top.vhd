-- VHDL std_logic_vector signals bind to SV 2-state BIT ports.
library ieee;
use ieee.std_logic_1164.all;
entity mixif_sv_bit_port is
  port (a, b : in  std_logic_vector(7 downto 0);
        n    : in  std_logic_vector(2 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of mixif_sv_bit_port is
  component rot_bit is
    port (a, b : in  std_logic_vector(7 downto 0);
          n    : in  std_logic_vector(2 downto 0);
          y    : out std_logic_vector(7 downto 0));
  end component;
begin
  u : rot_bit port map (a => a, b => b, n => n, y => y);
end architecture;
