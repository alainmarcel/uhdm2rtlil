-- The VHDL core: a saturating unsigned adder with a saturation flag.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity sat_core is
  generic (W : natural := 4);
  port (a, b : in  std_logic_vector(W-1 downto 0);
        y    : out std_logic_vector(W-1 downto 0);
        sat  : out std_logic);
end entity;

architecture rtl of sat_core is
  signal t : unsigned(W downto 0);
begin
  t   <= resize(unsigned(a), W+1) + unsigned(b);
  y   <= (others => '1') when t(W) = '1' else std_logic_vector(t(W-1 downto 0));
  sat <= t(W);
end architecture;
