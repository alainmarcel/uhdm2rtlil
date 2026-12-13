-- VHDL-2008 generic TYPE on an entity: one mux entity instantiated over a
-- std_logic_vector, an unsigned and a std_logic.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity gmux is
  generic (type T);
  port (a, b : in T; s : in std_logic; y : out T);
end entity;
architecture rtl of gmux is
begin
  y <= b when s = '1' else a;
end architecture;

library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl08_generic_type_entity is
  port (a, b : in  std_logic_vector(2 downto 0);
        s    : in  std_logic_vector(1 downto 0);
        y    : out std_logic_vector(2 downto 0);
        u    : out std_logic_vector(2 downto 0);
        z    : out std_logic);
end entity;
architecture rtl of vhdl08_generic_type_entity is
  signal ua, ub, uy : unsigned(2 downto 0);
begin
  ua <= unsigned(a); ub <= unsigned(b);
  m0 : entity work.gmux generic map (T => std_logic_vector(2 downto 0))
    port map (a => a, b => b, s => s(0), y => y);
  m1 : entity work.gmux generic map (T => unsigned(2 downto 0))
    port map (a => ua, b => ub + 1, s => s(1), y => uy);
  u <= std_logic_vector(uy);
  m2 : entity work.gmux generic map (T => std_logic)
    port map (a => a(2) xor b(0), b => a(0) and b(2), s => s(0) xor s(1), y => z);
end architecture;
