-- VHDL-2019 conditional analysis: `if VHDL_VERSION ... `elsif ... `else
-- `end if selects a port declaration and an architecture statement.
library ieee;
use ieee.std_logic_1164.all;

entity vhdl19_cond_analysis_port is
  port (a, b : in  std_logic_vector(3 downto 0);
`if VHDL_VERSION >= "2019" then
        e    : in  std_logic;
`else
        e    : in  std_logic_vector(1 downto 0);
`end if
        y    : out std_logic_vector(3 downto 0));
end entity;
architecture rtl of vhdl19_cond_analysis_port is
begin
`if VHDL_VERSION = "2008" then
  y <= a and b;
`elsif VHDL_VERSION = "2019" then
  y <= (a xor b) when e = '1' else (a or b);
`else
  y <= (others => '0');
`end if
end architecture;
