-- Generate statements with alternative labels: an if-generate whose
-- branches are labelled (`a1: ... end a1;`) and a case-generate likewise,
-- one child entity instantiated at three generic values.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity gal_child is
  generic (MODE : natural := 0);
  port (a, b : in std_logic_vector(3 downto 0);
        y, z : out std_logic_vector(3 downto 0));
end entity;
architecture rtl of gal_child is
begin
  g1 : if m0 : MODE = 0 generate
    y <= a and b;
  end m0;
  elsif m1 : MODE = 1 generate
    y <= a or b;
  end m1;
  else m2 : generate
    y <= a xor b;
  end m2;
  end generate g1;

  g2 : case MODE generate
    when c0 : 0 =>
      z <= std_logic_vector(unsigned(a) + unsigned(b));
    end c0;
    when c1 : 1 =>
      z <= std_logic_vector(unsigned(a) - unsigned(b));
    end c1;
    when c2 : others =>
      z <= not a;
    end c2;
  end generate g2;
end architecture;

library ieee;
use ieee.std_logic_1164.all;
entity vhdl19_generate_alt_labels is
  port (a, b : in std_logic_vector(3 downto 0);
        y0, y1, y2, z0, z1, z2 : out std_logic_vector(3 downto 0));
end entity;
architecture rtl of vhdl19_generate_alt_labels is
begin
  u0 : entity work.gal_child generic map (MODE => 0) port map (a, b, y0, z0);
  u1 : entity work.gal_child generic map (MODE => 1) port map (a, b, y1, z1);
  u2 : entity work.gal_child generic map (MODE => 2) port map (a, b, y2, z2);
end architecture;
