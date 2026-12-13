-- A VHDL entity whose input is a NESTED record (a record of records).
library ieee;
use ieee.std_logic_1164.all;
package nest_pkg is
  type opnd_rec is record
    a : std_logic_vector(7 downto 0);
    b : std_logic_vector(7 downto 0);
  end record;
  type req_rec is record
    op   : std_logic_vector(1 downto 0);
    opnd : opnd_rec;
  end record;
end package;

library ieee;
use ieee.std_logic_1164.all;
use work.nest_pkg.all;
entity nest_mid is
  port (r : in req_rec; y : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of nest_mid is
begin
  u : entity work.alu_core
    port map (op => r.op, a => r.opnd.a, b => r.opnd.b, y => y);
end architecture;
