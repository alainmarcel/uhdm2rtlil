-- VHDL wrapper: the halves of each operand are swapped by a concatenation
-- in an intermediate entity's port map (a VHDL-2008 expression actual) and
-- swapped back in the port map of the SV core.
library ieee;
use ieee.std_logic_1164.all;

entity bsat_mid is
  port (a_sw, b_sw : in  std_logic_vector(15 downto 0);
        s_sw       : out std_logic_vector(15 downto 0);
        ov_sw      : out std_logic_vector(1 downto 0));
end entity;

architecture rtl of bsat_mid is
  component bsat_core is
    port (a, b : in  std_logic_vector(15 downto 0);
          s    : out std_logic_vector(15 downto 0);
          ov   : out std_logic_vector(1 downto 0));
  end component;
  signal s : std_logic_vector(15 downto 0);
  signal ov : std_logic_vector(1 downto 0);
begin
  u : bsat_core port map (a => a_sw(7 downto 0) & a_sw(15 downto 8),
                          b => b_sw(7 downto 0) & b_sw(15 downto 8),
                          s => s, ov => ov);
  s_sw  <= s(7 downto 0) & s(15 downto 8);
  ov_sw <= ov(0) & ov(1);
end architecture;

library ieee;
use ieee.std_logic_1164.all;

entity mixed_vhdl_concat_portmap_sv_swap is
  port (a, b : in  std_logic_vector(15 downto 0);
        s    : out std_logic_vector(15 downto 0);
        ov   : out std_logic_vector(1 downto 0));
end entity;

architecture rtl of mixed_vhdl_concat_portmap_sv_swap is
  signal ssw : std_logic_vector(15 downto 0);
  signal osw : std_logic_vector(1 downto 0);
begin
  u : entity work.bsat_mid
    port map (a_sw => a(7 downto 0) & a(15 downto 8),
              b_sw => b(7 downto 0) & b(15 downto 8),
              s_sw => ssw, ov_sw => osw);
  s  <= ssw(7 downto 0) & ssw(15 downto 8);
  ov <= osw(0) & osw(1);
end architecture;
