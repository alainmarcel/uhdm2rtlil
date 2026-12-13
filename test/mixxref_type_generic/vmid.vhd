-- A VHDL-2008 entity with a TYPE GENERIC T: its ports are of type T, and
-- it hands them to the SV leaf.
library ieee;
use ieee.std_logic_1164.all;
entity vtyp is
  generic (type T);
  port (a, b : in  T;
        y    : out T);
end entity;
architecture rtl of vtyp is
  component add6_sv is
    port (a, b : in  std_logic_vector(5 downto 0);
          y    : out std_logic_vector(5 downto 0));
  end component;
begin
  u_s : add6_sv port map (a => a, b => b, y => y);
end architecture;
