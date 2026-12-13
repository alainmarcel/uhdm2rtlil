-- The VHDL level: a for-generate g of four SV leaves, one byte each.
library ieee;
use ieee.std_logic_1164.all;
entity vgen is
  port (a : in  std_logic_vector(31 downto 0);
        y : out std_logic_vector(31 downto 0));
end entity;
architecture rtl of vgen is
  component lf_sv is
    port (a : in  std_logic_vector(7 downto 0);
          y : out std_logic_vector(7 downto 0));
  end component;
begin
  g : for i in 0 to 3 generate
    u_s : lf_sv port map (a => a(8*i + 7 downto 8*i), y => y(8*i + 7 downto 8*i));
  end generate;
end architecture;
