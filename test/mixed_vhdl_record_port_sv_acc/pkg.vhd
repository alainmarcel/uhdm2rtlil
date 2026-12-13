-- Record types bundling the wrapper's ports for an intermediate entity.
library ieee;
use ieee.std_logic_1164.all;
package acc_pkg is
  type acc_in_t is record
    clr, en : std_logic;
    d       : std_logic_vector(7 downto 0);
  end record;
  type acc_out_t is record
    acc : std_logic_vector(7 downto 0);
    ovf : std_logic;
  end record;
end package;
