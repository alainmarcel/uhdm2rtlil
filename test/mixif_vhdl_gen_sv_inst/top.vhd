-- A VHDL for-generate instantiates the SV module once per lane, with a
-- parameter computed from the loop index.
library ieee;
use ieee.std_logic_1164.all;
entity mixif_vhdl_gen_sv_inst is
  port (a, b : in  std_logic_vector(31 downto 0);
        y    : out std_logic_vector(31 downto 0));
end entity;
architecture rtl of mixif_vhdl_gen_sv_inst is
  component rotadd_sv is
    generic (N : integer);
    port (a, b : in  std_logic_vector(7 downto 0);
          y    : out std_logic_vector(7 downto 0));
  end component;
begin
  g : for i in 0 to 3 generate
    u : rotadd_sv generic map (N => 2 * i + 1)
      port map (a => a(8*i + 7 downto 8*i), b => b(8*i + 7 downto 8*i),
                y => y(8*i + 7 downto 8*i));
  end generate;
end architecture;
