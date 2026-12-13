-- VHDL associates an SV vector port PIECE BY PIECE (individual
-- association of slices: d(15 downto 8) => hi, d(7 downto 0) => lo), and
-- likewise for the output.
library ieee;
use ieee.std_logic_1164.all;
entity mixif_partial_assoc_to_sv is
  port (d : in  std_logic_vector(15 downto 0);
        y : out std_logic_vector(15 downto 0));
end entity;
architecture rtl of mixif_partial_assoc_to_sv is
  component mul_sv is
    port (d : in  std_logic_vector(15 downto 0);
          y : out std_logic_vector(15 downto 0));
  end component;
  signal hi, lo : std_logic_vector(7 downto 0);
  signal yh, yl : std_logic_vector(7 downto 0);
begin
  hi <= d(15 downto 8);
  lo <= d(7 downto 0);
  u : mul_sv port map (d(15 downto 8) => hi, d(7 downto 0) => lo,
                       y(15 downto 8) => yh, y(7 downto 0) => yl);
  y <= yh & yl;
end architecture;
