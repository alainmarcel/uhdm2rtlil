-- A VHDL entity whose opcode port is an ENUMERATION type.  It hands the
-- position number ('pos) to the core as two bits.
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
  opv <= std_logic_vector(to_unsigned(op_t'pos(op), 2));
  u : entity work.alu_core port map (op => opv, a => a, b => b, y => y);
end architecture;
