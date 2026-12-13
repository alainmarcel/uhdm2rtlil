-- VHDL-2008 record with UNCONSTRAINED elements, constrained at the signal
-- declaration; fields are written and read back.
library ieee;
use ieee.std_logic_1164.all;

entity vhdl08_unconstrained_record is
  port (a : in  std_logic_vector(2 downto 0);
        b : in  std_logic_vector(4 downto 0);
        y : out std_logic_vector(2 downto 0);
        z : out std_logic_vector(4 downto 0));
end entity;

architecture rtl of vhdl08_unconstrained_record is
  type rec_t is record
    lo : std_logic_vector;
    hi : std_logic_vector;
  end record;
  signal r : rec_t(lo(2 downto 0), hi(4 downto 0));
begin
  r.lo <= a xor b(2 downto 0);
  r.hi <= b(3 downto 0) & (a(2) xor b(4));
  y <= r.lo;
  z <= r.hi;
end architecture;
