-- Entity c in library work.
entity c is port (a, b : in bit; y : out bit); end;
architecture rtl of c is begin y <= a xor b; end;
