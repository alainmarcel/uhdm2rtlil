-- A VHDL entity with an input port that has a DEFAULT value (en := '1') and
-- an output that its user may leave open.
library ieee;
use ieee.std_logic_1164.all;
entity en_mid is
  port (clk : in  std_logic;
        en  : in  std_logic := '1';
        d   : in  std_logic_vector(7 downto 0);
        q   : out std_logic_vector(7 downto 0);
        nz  : out std_logic);
end entity;
architecture rtl of en_mid is
  signal dd : std_logic_vector(7 downto 0);
  signal qq : std_logic_vector(7 downto 0);
begin
  dd <= d when en = '1' else (others => '0');
  u : entity work.acc_core port map (clk => clk, d => dd, q => qq);
  q  <= qq;
  nz <= '1' when qq /= x"00" else '0';
end architecture;
