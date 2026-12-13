-- Ascending and descending vectors assigned to each other and sliced in
-- both directions (element order follows position, not index).
library ieee;
use ieee.std_logic_1164.all;

entity vhdl08_slice_dir_mix is
  port (d : in  std_logic_vector(7 downto 0);
        y : out std_logic_vector(7 downto 0);
        z : out std_logic_vector(0 to 3));
end entity;

architecture rtl of vhdl08_slice_dir_mix is
  signal asc : std_logic_vector(0 to 7);
  signal mid : std_logic_vector(10 downto 3);
begin
  asc <= d;                       -- asc(0) = d(7)
  mid <= asc(4 to 7) & d(3 downto 0);
  y   <= mid(6 downto 3) & asc(1 to 4);
  z   <= asc(0) & asc(3) & mid(10 downto 9);
end architecture;
