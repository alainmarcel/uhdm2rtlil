-- VHDL-2008 case-generate: the alternative is picked by a generic, one
-- instance per alternative including 'others'.
library ieee;
use ieee.std_logic_1164.all;

entity v08cg_cell is
  generic (K : natural := 0);
  port (a, b : in  std_logic_vector(1 downto 0);
        y    : out std_logic_vector(1 downto 0));
end entity;

architecture rtl of v08cg_cell is
begin
  g : case K generate
    when c0: 0 => y <= a nand b;
    when c1: 1 | 2 => y <= a(0) & b(1);
    when c3: others => y <= not (a xnor b);
  end generate;
end architecture;

library ieee;
use ieee.std_logic_1164.all;

entity vhdl08_case_generate is
  port (a, b : in  std_logic_vector(1 downto 0);
        y0, y2, y5 : out std_logic_vector(1 downto 0));
end entity;

architecture rtl of vhdl08_case_generate is
begin
  u0 : entity work.v08cg_cell generic map (K => 0) port map (a, b, y0);
  u2 : entity work.v08cg_cell generic map (K => 2) port map (a, b, y2);
  u5 : entity work.v08cg_cell generic map (K => 5) port map (a, b, y5);
end architecture;
