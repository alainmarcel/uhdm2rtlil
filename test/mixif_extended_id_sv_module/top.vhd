-- VHDL names the mixed-case SV module and ports with EXTENDED identifiers
-- (\AluMid\, \OpCode\, ...), which keep their case exactly.
library ieee;
use ieee.std_logic_1164.all;
entity mixif_extended_id_sv_module is
  port (op   : in  std_logic_vector(1 downto 0);
        a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of mixif_extended_id_sv_module is
  component \AluMid\ is
    port (\OpCode\           : in  std_logic_vector(1 downto 0);
          \DataA\, \DataB\ : in  std_logic_vector(7 downto 0);
          \Result\           : out std_logic_vector(7 downto 0));
  end component;
begin
  u : \AluMid\ port map (\OpCode\ => op, \DataA\ => a, \DataB\ => b,
                          \Result\ => y);
end architecture;
