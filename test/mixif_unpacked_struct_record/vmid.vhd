-- A VHDL entity whose input is a RECORD; it unpacks the fields into the core.
library ieee;
use ieee.std_logic_1164.all;
package req_pkg is
  type req_rec is record
    op : std_logic_vector(1 downto 0);
    a  : std_logic_vector(7 downto 0);
    b  : std_logic_vector(7 downto 0);
  end record;
end package;

library ieee;
use ieee.std_logic_1164.all;
use work.req_pkg.all;
entity urec_mid is
  port (r : in req_rec; y : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of urec_mid is
begin
  u : entity work.alu_core port map (op => r.op, a => r.a, b => r.b, y => y);
end architecture;
