-- 'pos and 'val of discrete types (#2030): an enumeration converted to its
-- position and back, and a character's code.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl_pos_val_attr is
  port (sel : in  std_logic_vector(1 downto 0);
        c   : in  std_logic_vector(7 downto 0);
        a   : in  std_logic_vector(7 downto 0);
        y   : out std_logic_vector(7 downto 0);
        p   : out std_logic_vector(1 downto 0);
        k   : out std_logic_vector(7 downto 0));
end entity;

architecture rtl of vhdl_pos_val_attr is
  type op_t is (op_inc, op_dec, op_inv, op_swap);
  signal op : op_t;
  signal ch : character;
begin
  -- 'val: the enumeration literal at a position.
  op <= op_t'val(to_integer(unsigned(sel)));
  with op select y <=
    std_logic_vector(unsigned(a) + 1) when op_inc,
    std_logic_vector(unsigned(a) - 1) when op_dec,
    not a                            when op_inv,
    a(3 downto 0) & a(7 downto 4)    when op_swap;
  -- 'pos: back to the position number.
  p <= std_logic_vector(to_unsigned(op_t'pos(op), 2));
  -- A character from its code and back: character'val then character'pos.
  ch <= character'val(to_integer(unsigned(c)));
  k <= std_logic_vector(to_unsigned(character'pos(ch), 8));
end architecture;
