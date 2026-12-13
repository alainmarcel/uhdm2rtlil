-- Level 1 (VHDL) reads the leaf's internal t with a VHDL-2008 EXTERNAL NAME
-- whose path crosses the SV level: << signal .mixxref_vhdl_external_name_deep.u_m.u_l.t >>.
-- Tool-specific when the path crosses Verilog (Questa only).
library ieee;
use ieee.std_logic_1164.all;
entity mixxref_vhdl_external_name_deep is
  port (a    : in  std_logic_vector(7 downto 0);
        y, t : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of mixxref_vhdl_external_name_deep is
  component smid is
  port (a : in  std_logic_vector(7 downto 0);
        y : out std_logic_vector(7 downto 0));
  end component;
begin
  u_m : smid port map (a => a, y => y);
  t <= << signal .mixxref_vhdl_external_name_deep.u_m.u_l.t : std_logic_vector(7 downto 0) >>;
end architecture;
