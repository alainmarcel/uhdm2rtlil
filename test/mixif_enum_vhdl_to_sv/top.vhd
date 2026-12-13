-- VHDL drives an SV enum port with a VHDL enumeration signal whose literals
-- are in the same order.
library ieee;
use ieee.std_logic_1164.all;
package op_pkg is
  type op_t is (op_add, op_sub, op_and, op_xor);
end package;

library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
use work.op_pkg.all;
entity mixif_enum_vhdl_to_sv is
  port (op   : in  std_logic_vector(1 downto 0);
        a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of mixif_enum_vhdl_to_sv is
  component enum_mid is
    port (op   : in  op_t;
          a, b : in  std_logic_vector(7 downto 0);
          y    : out std_logic_vector(7 downto 0));
  end component;
  signal o : op_t;
begin
  with op select o <=
    op_add when "00",
    op_sub when "01",
    op_and when "10",
    op_xor when others;
  u : enum_mid port map (op => o, a => a, b => b, y => y);
end architecture;
