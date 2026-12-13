-- A ceil-log2 function and the constants that size the wrapper's ports.
package size_pkg is
  function clog2(n : positive) return natural;
  constant NBITS : positive := 12;
  constant IDXW  : natural;
end package;
package body size_pkg is
  function clog2(n : positive) return natural is
    variable r : natural := 0;
    variable p : positive := 1;
  begin
    while p < n loop
      p := p * 2;
      r := r + 1;
    end loop;
    return r;
  end function;
  constant IDXW : natural := clog2(NBITS);
end package body;
