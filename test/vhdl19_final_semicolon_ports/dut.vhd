-- VHDL-2019 optional final semicolon in interface lists: the port list of
-- an entity and of a component, and a subprogram's parameter list.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity fs_child is
  port (x : in  std_logic_vector(3 downto 0);
        q : out std_logic_vector(3 downto 0););
end entity;
architecture rtl of fs_child is
begin
  q <= std_logic_vector(unsigned(x) + 5);
end architecture;

library ieee;
use ieee.std_logic_1164.all;
entity vhdl19_final_semicolon_ports is
  port (a : in  std_logic_vector(3 downto 0);
        b : in  std_logic_vector(3 downto 0);
        y : out std_logic_vector(3 downto 0););
end entity;
architecture rtl of vhdl19_final_semicolon_ports is
  component fs_child is
    port (x : in  std_logic_vector(3 downto 0);
          q : out std_logic_vector(3 downto 0););
  end component;
  function mix(p : std_logic_vector(3 downto 0); r : std_logic_vector(3 downto 0);)
    return std_logic_vector is
  begin
    return p xor (r(0) & r(3 downto 1));
  end function;
  signal c : std_logic_vector(3 downto 0);
begin
  u : fs_child port map (x => a, q => c);
  y <= mix(c, b);
end architecture;
