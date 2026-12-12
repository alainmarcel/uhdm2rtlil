-- A second entity c, in library lib1 (libs.map).
entity c is port (a, b : in bit; y : out bit); end;
architecture rtl of c is begin y <= a and b; end;
