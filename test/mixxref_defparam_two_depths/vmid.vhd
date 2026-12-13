-- The VHDL level: instantiates the SV leaf WITHOUT naming its parameter.
library ieee;
use ieee.std_logic_1164.all;
entity vmid is
  port (a : in  std_logic_vector(7 downto 0);
        y : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of vmid is
  component lf_sv is
    port (a : in  std_logic_vector(7 downto 0);
          y : out std_logic_vector(7 downto 0));
  end component;
begin
  u_s : lf_sv port map (a => a, y => y);
end architecture;
