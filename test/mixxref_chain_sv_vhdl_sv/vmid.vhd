-- The VHDL level: its generic N comes from SV, and it passes N + 1 on.
library ieee;
use ieee.std_logic_1164.all;
entity vchain is
  generic (N : natural := 2);
  port (a, b : in  std_logic_vector(N downto 0);
        s    : out std_logic_vector(N downto 0);
        co   : out std_logic);
end entity;
architecture rtl of vchain is
  component add_sv is
    generic (W : integer := 4);
    port (a, b : in  std_logic_vector(W - 1 downto 0);
          s    : out std_logic_vector(W - 1 downto 0);
          co   : out std_logic);
  end component;
begin
  u_s : add_sv generic map (W => N + 1) port map (a => a, b => b, s => s, co => co);
end architecture;
