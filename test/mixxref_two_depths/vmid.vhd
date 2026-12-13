-- The VHDL level instantiates the SV leaf with W => 9.
library ieee;
use ieee.std_logic_1164.all;
entity vdeep is
  port (a : in  std_logic_vector(7 downto 0);
        y : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of vdeep is
  component lf_sv is
    generic (W : integer := 4);
    port (a : in  std_logic_vector(7 downto 0);
          y : out std_logic_vector(7 downto 0));
  end component;
begin
  u_s : lf_sv generic map (W => 9) port map (a => a, y => y);
end architecture;
