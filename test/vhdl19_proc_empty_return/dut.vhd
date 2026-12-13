-- An empty `return;` leaving a procedure early, from inside an if and from
-- inside a loop, with the outputs already assigned on the way out.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl19_proc_empty_return is
  port (a : in  std_logic_vector(3 downto 0);
        b : in  std_logic_vector(3 downto 0);
        y : out std_logic_vector(3 downto 0);
        n : out std_logic_vector(2 downto 0));
end entity;
architecture rtl of vhdl19_proc_empty_return is
  procedure clip(x, lim : in unsigned(3 downto 0); variable o : out unsigned(3 downto 0)) is
  begin
    o := lim;
    if x > lim then
      return;
    end if;
    o := x;
  end procedure;
  procedure first_one(x : in std_logic_vector(3 downto 0); variable p : out unsigned(2 downto 0)) is
  begin
    p := "100";
    for i in 3 downto 0 loop
      if x(i) = '1' then
        p := to_unsigned(i, 3);
        return;
      end if;
    end loop;
  end procedure;
begin
  process (all)
    variable o : unsigned(3 downto 0);
    variable p : unsigned(2 downto 0);
  begin
    clip(unsigned(a), unsigned(b), o);
    first_one(a xor b, p);
    y <= std_logic_vector(o);
    n <= std_logic_vector(p);
  end process;
end architecture;
