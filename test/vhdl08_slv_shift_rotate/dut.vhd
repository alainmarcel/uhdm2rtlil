-- VHDL-2008 sll / srl / rol / ror directly on std_logic_vector (defined
-- by std_logic_1164 in 2008), with a variable amount.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl08_slv_shift_rotate is
  port (x : in  std_logic_vector(4 downto 0);
        n : in  std_logic_vector(2 downto 0);
        o_sll, o_srl, o_rol, o_ror : out std_logic_vector(4 downto 0));
end entity;

architecture rtl of vhdl08_slv_shift_rotate is
  signal k : natural range 0 to 7;
begin
  k <= to_integer(unsigned(n));
  o_sll <= x sll k;
  o_srl <= x srl k;
  o_rol <= x rol k;
  o_ror <= x ror k;
end architecture;
