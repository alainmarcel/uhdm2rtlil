-- A selection of a STRING-valued call (GhdlSynth paren9): the function
-- returns an unconstrained string, sized here by its literals, and the
-- slice indexes it as (1 to W).
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl_string_value_select is
  port (n      : in  std_logic_vector(1 downto 0);
        en     : in  std_logic;
        he, ld : out std_logic;
        ah     : out std_logic);
end;

architecture rtl of vhdl_string_value_select is
  function a return string is begin return "hello"; end a;
  function g(k : natural) return string is
  begin
    if k = 0 then return "hello";
    elsif k = 1 then return "world";
    else return "shell"; end if;
  end g;
  signal k : natural range 0 to 3;
begin
  k  <= to_integer(unsigned(n));
  he <= '1' when g(k)(1 to 2) = "he" else '0';
  ld <= '1' when g(k)(4 to 5) = "ld" else '0';
  ah <= en when a(1 to 2) = "he" else not en;
end;
