-- VHDL passes integer generics to the SV shim, which builds the struct
-- parameter from them.
library ieee;
use ieee.std_logic_1164.all;
entity mixif_struct_param_shim is
  port (a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of mixif_struct_param_shim is
  component cfg_shim is
    generic (KEY : integer; SUB : integer);
    port (a, b : in  std_logic_vector(7 downto 0);
          y    : out std_logic_vector(7 downto 0));
  end component;
begin
  u : cfg_shim generic map (KEY => 16#3C#, SUB => 1)
               port map (a => a, b => b, y => y);
end architecture;
