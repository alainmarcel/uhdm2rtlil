-- The COMPONENT declaration gives the generic a default (W := 7) that
-- differs from the SV module's (4); the instance has no generic map, so
-- the component's default is the actual (VHDL default binding).
library ieee;
use ieee.std_logic_1164.all;
entity mixif_component_generic_default is
  port (a, b : in  std_logic_vector(6 downto 0);
        s    : out std_logic_vector(6 downto 0);
        co   : out std_logic);
end entity;
architecture rtl of mixif_component_generic_default is
  component add_sv is
    generic (W : integer := 7);
    port (a, b : in  std_logic_vector(W - 1 downto 0);
          s    : out std_logic_vector(W - 1 downto 0);
          co   : out std_logic);
  end component;
begin
  u : add_sv port map (a => a, b => b, s => s, co => co);
end architecture;
