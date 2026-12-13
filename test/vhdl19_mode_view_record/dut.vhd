-- VHDL-2019 mode views: a record port whose element modes come from a
-- `view` (one view per side), connecting a requester to a responder.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

package bus_pkg is
  type bus_t is record
    req : std_logic_vector(3 downto 0);
    ack : std_logic;
    dat : std_logic_vector(3 downto 0);
  end record;
  view requester_v of bus_t is
    req : out;
    ack, dat : in;
  end view;
  view responder_v of bus_t is
    req : in;
    ack, dat : out;
  end view;
end package;

library ieee;
use ieee.std_logic_1164.all;
use work.bus_pkg.all;
entity requester is
  port (m : view requester_v; x : in std_logic_vector(3 downto 0);
        y : out std_logic_vector(3 downto 0); k : out std_logic);
end entity;
architecture rtl of requester is
begin
  m.req <= x;
  y <= m.dat;
  k <= m.ack;
end architecture;

library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
use work.bus_pkg.all;
entity responder is
  port (s : view responder_v; c : in std_logic_vector(3 downto 0));
end entity;
architecture rtl of responder is
begin
  s.dat <= std_logic_vector(unsigned(s.req) + unsigned(c));
  s.ack <= s.req(0) xor c(3);
end architecture;

library ieee;
use ieee.std_logic_1164.all;
use work.bus_pkg.all;
entity vhdl19_mode_view_record is
  port (a, c : in std_logic_vector(3 downto 0);
        y    : out std_logic_vector(3 downto 0);
        k    : out std_logic);
end entity;
architecture rtl of vhdl19_mode_view_record is
  signal b : bus_t;
begin
  u_req : entity work.requester port map (m => b, x => a, y => y, k => k);
  u_rsp : entity work.responder port map (s => b, c => c);
end architecture;
