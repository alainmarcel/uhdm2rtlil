-- VHDL instantiates the shim that fixes the SV type parameter.
library ieee;
use ieee.std_logic_1164.all;
entity mixif_type_param_shim is
  port (op   : in  std_logic_vector(1 downto 0);
        a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of mixif_type_param_shim is
  component tp_shim is
    port (op   : in  std_logic_vector(1 downto 0);
        a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
  end component;
begin
  u : tp_shim port map (op => op, a => a, b => b, y => y);
end architecture;
