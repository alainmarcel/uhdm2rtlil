-- VHDL wrapper: an intermediate entity declares its ports with ASCENDING
-- ranges (0 to 7); association is positional, so the element order is
-- kept and the SV core sees the same bits in the same places.
library ieee;
use ieee.std_logic_1164.all;

entity gray_mid is
  port (bin, gin   : in  std_logic_vector(0 to 7);
        gray, bout : out std_logic_vector(0 to 7));
end entity;

architecture rtl of gray_mid is
  component gray_core is
    port (bin, gin   : in  std_logic_vector(7 downto 0);
          gray, bout : out std_logic_vector(7 downto 0));
  end component;
begin
  u : gray_core port map (bin => bin, gin => gin, gray => gray, bout => bout);
end architecture;

library ieee;
use ieee.std_logic_1164.all;

entity mixed_vhdl_to_range_sv_gray is
  port (bin, gin   : in  std_logic_vector(7 downto 0);
        gray, bout : out std_logic_vector(7 downto 0));
end entity;

architecture rtl of mixed_vhdl_to_range_sv_gray is
begin
  u : entity work.gray_mid port map (bin, gin, gray, bout);
end architecture;
