-- Two entities named c in two libraries (Surelog #4525, #3846): work.c and
-- lib1.c must stay distinct, `work@c` and `lib1@c`.  Before #4525 both
-- instances bound to lib1's architecture.
library lib1;
entity vhdl_two_libraries is
  port (a, b : in bit; y0, y1 : out bit);
end;
architecture rtl of vhdl_two_libraries is
begin
  i0: entity work.c port map (a => a, b => b, y => y0);
  i1: entity lib1.c port map (a => a, b => b, y => y1);
end;
