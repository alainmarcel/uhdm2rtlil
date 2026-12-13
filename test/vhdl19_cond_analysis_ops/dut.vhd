-- VHDL-2019 conditional analysis expressions: and / or / not / xor,
-- relational operators and parentheses over VHDL_VERSION, nested `if.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl19_cond_analysis_ops is
  port (a : in  std_logic_vector(3 downto 0);
        b : in  std_logic_vector(3 downto 0);
        y : out std_logic_vector(3 downto 0);
        z : out std_logic_vector(3 downto 0));
end entity;
architecture rtl of vhdl19_cond_analysis_ops is
begin
`if (VHDL_VERSION > "2008") and not (VHDL_VERSION < "1993") then
  `if VHDL_VERSION /= "2019" or VHDL_VERSION = "1987" then
  y <= (others => '1');
  `else
  y <= std_logic_vector(unsigned(a) + unsigned(b));
  `end if
`else
  y <= a;
`end if
`if (VHDL_VERSION = "2019") xor (VHDL_VERSION = "2008") then
  z <= std_logic_vector(unsigned(a) - unsigned(b));
`else
  z <= b;
`end
end architecture;
