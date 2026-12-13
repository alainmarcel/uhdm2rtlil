-- Level 2 (VHDL): generic N (default 2) -> level 3's M = N + 1.
library ieee;
use ieee.std_logic_1164.all;
entity vmid is
  generic (N : natural := 2);
  port (a : in  std_logic_vector(7 downto 0);
        y : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of vmid is
  component smid is
    generic (M : integer := 5);
    port (a : in  std_logic_vector(7 downto 0);
          y : out std_logic_vector(7 downto 0));
  end component;
begin
  u_b : smid generic map (M => N + 1) port map (a => a, y => y);
end architecture;
