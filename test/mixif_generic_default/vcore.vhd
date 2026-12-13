-- VHDL core: a W-bit adder with carry out; W is an INTEGER generic.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
entity add_core is
  generic (W : positive := 5);
  port (a, b : in  std_logic_vector(W - 1 downto 0);
        s    : out std_logic_vector(W - 1 downto 0);
        co   : out std_logic);
end entity;
architecture rtl of add_core is
  signal t : unsigned(W downto 0);
begin
  t  <= resize(unsigned(a), W + 1) + resize(unsigned(b), W + 1);
  s  <= std_logic_vector(t(W - 1 downto 0));
  co <= t(W);
end architecture;
