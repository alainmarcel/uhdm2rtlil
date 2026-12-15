-- `x <= d when registered(clk, REG)` (#2027): with REG false the function
-- returns TRUE, there is no edge, and the statement is a wire (w); with REG
-- true it is a flop (q).
library ieee;
use ieee.std_logic_1164.all;

-- The edge test inside a function (GhdlGna issue317, PoC's components).
package edge_fn is
  function ite(cond : boolean; value1 : boolean; value2 : boolean) return boolean;
  function registered(signal Clock : std_logic; constant IsRegistered : boolean) return boolean;
end package;

package body edge_fn is
  function ite(cond : boolean; value1 : boolean; value2 : boolean) return boolean is
  begin
    if cond then
      return value1;
    else
      return value2;
    end if;
  end function;

  function registered(signal Clock : std_logic; constant IsRegistered : boolean) return boolean is
  begin
    return ite(IsRegistered, rising_edge(Clock), TRUE);
  end function;
end package body;

library ieee;
use ieee.std_logic_1164.all;
use work.edge_fn.all;

entity vhdl_edge_fn_unregistered is
  generic (REG_IN : boolean := true; REG_OUT : boolean := false);
  port (
    clk  : in  std_logic;
    a, b : in  std_logic_vector(3 downto 0);
    q, w : out std_logic_vector(3 downto 0));
end entity;

architecture rtl of vhdl_edge_fn_unregistered is
begin
  q <= a and b when registered(clk, REG_IN);
  w <= a or b  when registered(clk, REG_OUT);
end architecture;
