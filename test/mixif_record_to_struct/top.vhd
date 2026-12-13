-- VHDL drives an SV packed-struct port with a RECORD signal whose elements
-- mirror the struct's fields in order (component declaration with the record
-- type on the port).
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
entity mixif_record_to_struct is
  port (op   : in  std_logic_vector(1 downto 0);
        a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of mixif_record_to_struct is
  component st_mid is
    port (r : in req_rec; y : out std_logic_vector(7 downto 0));
  end component;
  signal r : req_rec;
begin
  r <= (op => op, a => a, b => b);
  u : st_mid port map (r => r, y => y);
end architecture;
