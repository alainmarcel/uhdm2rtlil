-- VHDL-2008 generic subprograms: a function with a generic list (a type and
-- a constant), instantiated twice with `function f is new g generic map`.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl08_generic_subprogram is
  port (a : in  std_logic_vector(3 downto 0);
        b : in  std_logic_vector(3 downto 0);
        y : out std_logic_vector(3 downto 0);
        z : out std_logic_vector(3 downto 0));
end entity;
architecture rtl of vhdl08_generic_subprogram is
  function rotk generic (K : natural)
    parameter (x : std_logic_vector(3 downto 0)) return std_logic_vector is
  begin
    return x(3 - K downto 0) & x(3 downto 4 - K);
  end function;
  function rot1 is new rotk generic map (K => 1);
  function rot3 is new rotk generic map (K => 3);
begin
  y <= rot1(a) xor b;
  z <= rot3(b) and not a;
end architecture;
