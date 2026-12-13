-- A net's initial value (#2041): an out / inout port nothing drives reads
-- its default, a signal nothing assigns holds its `:= v`, as in GHDL.
library ieee;
use ieee.std_logic_1164.all;

entity niv_child is
  port (c : in  std_logic;
        a : in  std_logic_vector(3 downto 0);
        y : out std_logic_vector(3 downto 0));
end;

architecture rtl of niv_child is
begin
  y <= a when c = '1' else not a;
end;

library ieee;
use ieee.std_logic_1164.all;

entity vhdl_net_initial_value is
  port (a  : in    std_logic_vector(3 downto 0);
        q0 : inout std_logic := '1';
        q1 : out   std_logic_vector(2 downto 0) := "101";
        y  : out   std_logic_vector(3 downto 0);
        z  : out   std_logic_vector(3 downto 0));
end;

architecture rtl of vhdl_net_initial_value is
  signal k : std_logic_vector(3 downto 0) := "0110";
begin
  u : entity work.niv_child port map (c => q0, a => a, y => y);
  z <= a xor k;
end;
