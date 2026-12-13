-- A VHDL generic sizes an SV parameterized interface through the shim.
library ieee;
use ieee.std_logic_1164.all;
entity mixif_iface_param_shim is
  generic (N : positive := 10);
  port (a, b : in  std_logic_vector(N - 1 downto 0);
        s    : out std_logic_vector(N - 1 downto 0);
        co   : out std_logic);
end entity;
architecture rtl of mixif_iface_param_shim is
  component add_flat is
    generic (W : integer);
    port (a, b : in  std_logic_vector(W - 1 downto 0);
          s    : out std_logic_vector(W - 1 downto 0);
          co   : out std_logic);
  end component;
begin
  u : add_flat generic map (W => N) port map (a => a, b => b, s => s, co => co);
end architecture;
