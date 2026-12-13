-- VHDL can only name those ports, and the module, with EXTENDED
-- identifiers: \bus\, \in\, \out\, \signal\, \alu.mid\.
library ieee;
use ieee.std_logic_1164.all;
entity mixif_reserved_word_ports is
  port (op   : in  std_logic_vector(1 downto 0);
        a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of mixif_reserved_word_ports is
  component \alu.mid\ is
    port (\bus\          : in  std_logic_vector(1 downto 0);
          \in\, \out\  : in  std_logic_vector(7 downto 0);
          \signal\       : out std_logic_vector(7 downto 0));
  end component;
begin
  u : \alu.mid\ port map (\bus\ => op, \in\ => a, \out\ => b,
                           \signal\ => y);
end architecture;
