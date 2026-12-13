-- The component declares the SV module's ports in a DIFFERENT ORDER and is
-- instantiated POSITIONALLY: positional association follows the
-- component's order, and the component binds to the module BY NAME.
library ieee;
use ieee.std_logic_1164.all;
entity mixif_component_port_order is
  port (op   : in  std_logic_vector(1 downto 0);
        a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of mixif_component_port_order is
  component alu_sv is
    port (y    : out std_logic_vector(7 downto 0);
          b, a : in  std_logic_vector(7 downto 0);
          op   : in  std_logic_vector(1 downto 0));
  end component;
begin
  u : alu_sv port map (y, b, a, op);
end architecture;
