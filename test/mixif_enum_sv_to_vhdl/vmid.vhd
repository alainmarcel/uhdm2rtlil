-- A VHDL entity whose opcode port is an ENUMERATION type.  It decodes the
-- literal into the core's two-bit opcode.
library ieee;
use ieee.std_logic_1164.all;
package op_pkg is
  type op_t is (op_add, op_sub, op_and, op_xor);
end package;

library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
use work.op_pkg.all;
entity enum_mid is
  port (op   : in  op_t;
        a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of enum_mid is
  signal opv : std_logic_vector(1 downto 0);
begin
  with op select opv <=
    "00" when op_add,
    "01" when op_sub,
    "10" when op_and,
    "11" when op_xor;
  u : entity work.alu_core port map (op => opv, a => a, b => b, y => y);
end architecture;
