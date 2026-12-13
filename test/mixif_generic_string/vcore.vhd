-- VHDL core: the operation is named by a STRING generic.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
entity str_core is
  generic (MODE : string := "ADD");
  port (a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of str_core is
begin
  g_add : if MODE = "ADD" generate
    y <= std_logic_vector(unsigned(a) + unsigned(b));
  end generate;
  g_sub : if MODE = "SUB" generate
    y <= std_logic_vector(unsigned(a) - unsigned(b));
  end generate;
  g_xor : if MODE = "XOR" generate
    y <= a xor b;
  end generate;
end architecture;
