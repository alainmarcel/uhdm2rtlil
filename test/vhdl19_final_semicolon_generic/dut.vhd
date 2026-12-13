-- VHDL-2019 optional final semicolon in a GENERIC list (entity and
-- generic map use), and in a procedure's parameter list.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity fsg_child is
  generic (OFS : natural := 1; INV : boolean := false;);
  port (x : in  std_logic_vector(3 downto 0);
        q : out std_logic_vector(3 downto 0));
end entity;
architecture rtl of fsg_child is
  procedure step(variable v : inout unsigned(3 downto 0); k : in natural;) is
  begin
    v := v + k;
  end procedure;
begin
  process (all)
    variable v : unsigned(3 downto 0);
  begin
    v := unsigned(x);
    step(v, OFS);
    if INV then
      v := not v;
    end if;
    q <= std_logic_vector(v);
  end process;
end architecture;

library ieee;
use ieee.std_logic_1164.all;
entity vhdl19_final_semicolon_generic is
  port (a : in  std_logic_vector(3 downto 0);
        y : out std_logic_vector(3 downto 0);
        z : out std_logic_vector(3 downto 0));
end entity;
architecture rtl of vhdl19_final_semicolon_generic is
begin
  u0 : entity work.fsg_child generic map (OFS => 3, INV => true) port map (a, y);
  u1 : entity work.fsg_child port map (a, z);
end architecture;
