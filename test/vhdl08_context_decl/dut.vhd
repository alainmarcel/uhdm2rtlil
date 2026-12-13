-- VHDL-2008 context declaration: the library and use clauses come from
-- `context work.arith_ctx;` (a context may not name WORK, so the user
-- package is used separately).
library ieee;
use ieee.std_logic_1164.all;
package ctx_pkg is
  constant MASK : std_logic_vector(4 downto 0) := "10110";
end package;

context arith_ctx is
  library ieee;
  use ieee.std_logic_1164.all;
  use ieee.numeric_std.all;
end context;

context work.arith_ctx;
use work.ctx_pkg.all;

entity vhdl08_context_decl is
  port (a : in  std_logic_vector(4 downto 0);
        b : in  std_logic_vector(3 downto 0);
        y : out std_logic_vector(4 downto 0));
end entity;
architecture rtl of vhdl08_context_decl is
begin
  y <= std_logic_vector(unsigned(a xor MASK) + unsigned(b));
end architecture;
