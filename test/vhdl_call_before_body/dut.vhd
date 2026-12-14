-- A call of an overload whose body comes later in the package body
-- (#2030, GhdlGna issue578): div_ceil's sel(cond, 1, 0) must be the
-- integer sel.  Surelog left it unbound and the UHDM elaborator bound it by
-- name to the std_logic_vector one, so div_ceil(7, 2) gave 3.
library ieee;
use ieee.std_logic_1164.all;
package p is
  function sel(c : boolean; t : integer; f : integer) return integer;
  function sel(c : boolean; t : std_logic_vector; f : std_logic_vector)
    return std_logic_vector;
  function sel(c : boolean; t : std_logic; f : std_logic) return std_logic;
  function div_ceil(a : integer; b : integer) return integer;
end package;
package body p is
  function sel(c : boolean; t : std_logic; f : std_logic) return std_logic is
  begin
    if c then return t; end if;
    return f;
  end function;
  function div_ceil(a : integer; b : integer) return integer is
  begin
    return a / b + sel(a mod b /= 0, 1, 0);
  end function;
  function sel(c : boolean; t : integer; f : integer) return integer is
  begin
    if c then return t; else return f; end if;
  end function;
  function sel(c : boolean; t : std_logic_vector; f : std_logic_vector)
    return std_logic_vector is
  begin
    if c then return t; else return f; end if;
  end function;
end package body;

library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
use work.p.all;
entity vhdl_call_before_body is
  port (a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of vhdl_call_before_body is
begin
  y <= std_logic_vector(to_unsigned(
         div_ceil(to_integer(unsigned(a)), to_integer(unsigned(b)) + 1), 8));
end architecture;
