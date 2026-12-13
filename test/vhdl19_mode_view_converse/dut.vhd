-- VHDL-2019 mode views with 'converse: the responder's view is the
-- requester's view reversed, once through an alias and once inline.
library ieee;
use ieee.std_logic_1164.all;

package cv_pkg is
  type hs_t is record
    valid : std_logic;
    data  : std_logic_vector(2 downto 0);
    ready : std_logic;
  end record;
  view src_v of hs_t is
    valid, data : out;
    ready : in;
  end view;
  alias snk_v is src_v'converse;
end package;

library ieee;
use ieee.std_logic_1164.all;
use work.cv_pkg.all;
entity hs_src is
  port (p : view src_v; d : in std_logic_vector(3 downto 0); r : out std_logic);
end entity;
architecture rtl of hs_src is
begin
  p.valid <= d(3);
  p.data  <= d(2 downto 0);
  r <= p.ready and d(3);
end architecture;

library ieee;
use ieee.std_logic_1164.all;
use work.cv_pkg.all;
entity hs_snk is
  port (p : view snk_v; q : view src_v'converse;
        o : out std_logic_vector(3 downto 0); g : in std_logic);
end entity;
architecture rtl of hs_snk is
begin
  p.ready <= g or p.data(0);
  q.ready <= not g;
  o <= (p.data xor q.data) & (p.valid and q.valid);
end architecture;

library ieee;
use ieee.std_logic_1164.all;
use work.cv_pkg.all;
entity vhdl19_mode_view_converse is
  port (d0, d1 : in std_logic_vector(3 downto 0);
        g      : in std_logic;
        o      : out std_logic_vector(3 downto 0);
        r0, r1 : out std_logic);
end entity;
architecture rtl of vhdl19_mode_view_converse is
  signal h0, h1 : hs_t;
begin
  s0 : entity work.hs_src port map (p => h0, d => d0, r => r0);
  s1 : entity work.hs_src port map (p => h1, d => d1, r => r1);
  k  : entity work.hs_snk port map (p => h0, q => h1, o => o, g => g);
end architecture;
