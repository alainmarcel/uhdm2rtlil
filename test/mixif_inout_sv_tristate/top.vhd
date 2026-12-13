-- VHDL passes its own INOUT port straight to the SV module's inout port.
library ieee;
use ieee.std_logic_1164.all;
entity mixif_inout_sv_tristate is
  port (oe : in    std_logic;
        d  : in    std_logic_vector(7 downto 0);
        p  : inout std_logic_vector(7 downto 0);
        q  : out   std_logic_vector(7 downto 0);
        act : out  std_logic);
end entity;
architecture rtl of mixif_inout_sv_tristate is
  component pad_sv is
    port (oe : in    std_logic;
          d  : in    std_logic_vector(7 downto 0);
          p  : inout std_logic_vector(7 downto 0);
          q  : out   std_logic_vector(7 downto 0);
        act : out  std_logic);
  end component;
begin
  u : pad_sv port map (oe => oe, d => d, p => p, q => q, act => act);
end architecture;
