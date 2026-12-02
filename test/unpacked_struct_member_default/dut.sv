// Members of an unpacked structure can have default values (LRM 7.2.2):
// `bit [3:0] lo = c;` initializes p1.lo.  The reader ignored them, so lo
// read X (sv-tests unpacked-structures-members-default-value).  An initial
// write of another member must merge on top of the default.
module dut(output logic [3:0] lo, hi, l2);
  parameter c = 4'h5;
  struct {
    bit [3:0] lo = c;
    bit [3:0] hi;
  } p1;
  struct {
    bit [3:0] a = 4'h3;
    bit [3:0] b = 4'h9;
  } p2;
  initial p1.hi = 4'ha;
  assign lo = p1.lo;
  assign hi = p1.hi;
  assign l2 = p2.b;
endmodule
