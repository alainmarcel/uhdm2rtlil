-- VHDL-2008 if-generate with elsif / else branches, chosen per instance
-- by a generic: three instances take the three branches.
library ieee;
use ieee.std_logic_1164.all;

entity v08ig_cell is
  generic (MODE : natural := 0);
  port (a, b : in  std_logic_vector(1 downto 0);
        y    : out std_logic_vector(1 downto 0));
end entity;

architecture rtl of v08ig_cell is
begin
  g : if m0: MODE = 0 generate
    y <= a and b;
  elsif m1: MODE = 1 generate
    y <= a or b;
  else m2: generate
    y <= a xor b;
  end generate;
end architecture;

library ieee;
use ieee.std_logic_1164.all;

entity vhdl08_if_generate_elsif is
  port (a, b : in  std_logic_vector(1 downto 0);
        y0, y1, y2 : out std_logic_vector(1 downto 0));
end entity;

architecture rtl of vhdl08_if_generate_elsif is
begin
  u0 : entity work.v08ig_cell generic map (MODE => 0) port map (a, b, y0);
  u1 : entity work.v08ig_cell generic map (MODE => 1) port map (a, b, y1);
  u2 : entity work.v08ig_cell generic map (MODE => 7) port map (a, b, y2);
end architecture;
