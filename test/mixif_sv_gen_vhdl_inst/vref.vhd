-- Reference only: the same four lanes built by a VHDL for-generate.
library ieee;
use ieee.std_logic_1164.all;
entity lanes_ref is
  port (a, b : in  std_logic_vector(31 downto 0);
        y    : out std_logic_vector(31 downto 0));
end entity;
architecture rtl of lanes_ref is
begin
  g : for i in 0 to 3 generate
    u : entity work.rotadd_core generic map (N => 2 * i + 1)
      port map (a => a(8*i + 7 downto 8*i), b => b(8*i + 7 downto 8*i),
                y => y(8*i + 7 downto 8*i));
  end generate;
end architecture;
