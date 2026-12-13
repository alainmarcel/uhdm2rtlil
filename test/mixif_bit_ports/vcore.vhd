-- VHDL core with BIT and BIT_VECTOR ports (2-state VHDL types).
entity bit_core is
  port (a, b : in  bit_vector(7 downto 0);
        inv  : in  bit;
        y    : out bit_vector(7 downto 0);
        par  : out bit);
end entity;
architecture rtl of bit_core is
  signal t : bit_vector(7 downto 0);
begin
  t   <= (a and b) xor (a(6 downto 0) & a(7));
  y   <= t xor (7 downto 0 => inv);
  par <= t(0) xor t(1) xor t(2) xor t(3) xor t(4) xor t(5) xor t(6) xor t(7);
end architecture;
