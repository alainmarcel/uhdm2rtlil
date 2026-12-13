-- VHDL-2019 sequential block statement: a `block` inside a process with
-- its own variable declarations, nested once.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl19_seq_block is
  port (a, b : in  std_logic_vector(3 downto 0);
        y    : out std_logic_vector(3 downto 0);
        z    : out std_logic_vector(3 downto 0));
end entity;
architecture rtl of vhdl19_seq_block is
begin
  process (all)
    variable acc : unsigned(3 downto 0);
  begin
    acc := unsigned(a);
    outer : block is
      variable t : unsigned(3 downto 0);
    begin
      t := acc + unsigned(b);
      inner : block is
        variable u : unsigned(3 downto 0);
      begin
        u := t xor unsigned(b);
        z <= std_logic_vector(u);
      end block inner;
      acc := t;
    end block outer;
    y <= std_logic_vector(acc);
  end process;
end architecture;
