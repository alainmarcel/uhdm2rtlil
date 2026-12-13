-- A bit-reversal function, applied twice by the wrapper.
library ieee;
use ieee.std_logic_1164.all;
package rev_pkg is
  function rev(v : std_logic_vector) return std_logic_vector;
end package;
package body rev_pkg is
  function rev(v : std_logic_vector) return std_logic_vector is
    variable r : std_logic_vector(v'range);
  begin
    for i in v'range loop
      r(i) := v(v'high + v'low - i);
    end loop;
    return r;
  end function;
end package body;
