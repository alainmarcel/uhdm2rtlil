-- A signal named like a constant of a package it never uses: the
-- reference is bound to the signal (GhdlVests ch_08_fg_08_02), and must
-- not read the package constant `q.sel` = a2.
package q is
  type st is (a0, a1, a2, a3, a4, a5);
  constant sel : st := a2;
end package q;

library ieee;
use ieee.std_logic_1164.all;
use work.q.st;   -- the type and its "=", not the constant sel

entity vhdl_pkg_const_shadow is
  port (s       : in  std_logic_vector(2 downto 0);
        hit5    : out std_logic;
        hit2    : out std_logic);
end entity;

architecture a of vhdl_pkg_const_shadow is
  signal sel : work.q.st;
begin
  with s select sel <=
    work.q.a0 when "000",
    work.q.a1 when "001",
    work.q.a2 when "010",
    work.q.a3 when "011",
    work.q.a4 when "100",
    work.q.a5 when others;
  hit5 <= '1' when sel = work.q.a5 else '0';
  hit2 <= '1' when sel = work.q.a2 else '0';
end architecture;
