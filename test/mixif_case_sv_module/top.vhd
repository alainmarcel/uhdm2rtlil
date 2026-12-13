-- VHDL is case-insensitive: the component ALUMID / its ports OPCODE ...
-- name the SV module AluMid and its mixed-case ports (Questa / Surelog
-- match them ignoring case when that is unambiguous).
library ieee;
use ieee.std_logic_1164.all;
entity mixif_case_sv_module is
  port (op   : in  std_logic_vector(1 downto 0);
        a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of mixif_case_sv_module is
  component ALUMID is
    port (OPCODE       : in  std_logic_vector(1 downto 0);
          DATAA, DATAB : in  std_logic_vector(7 downto 0);
          RESULT       : out std_logic_vector(7 downto 0));
  end component;
begin
  u : ALUMID port map (OPCODE => op, DATAA => a, DATAB => b, RESULT => y);
end architecture;
