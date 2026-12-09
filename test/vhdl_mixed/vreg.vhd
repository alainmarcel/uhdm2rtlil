-- A VHDL register instantiated from SystemVerilog: a generic width, a
-- synchronous output, an output with an active-low asynchronous reset,
-- and a constant from a VHDL package.
library ieee;
use ieee.std_logic_1164.all;
use work.mix_pkg.all;

entity vreg is
  generic (W : natural := 4);
  port (clk   : in  std_logic;
        rst_n : in  std_logic;
        d     : in  std_logic_vector(W - 1 downto 0);
        q     : out std_logic_vector(W - 1 downto 0);
        qr    : out std_logic_vector(W - 1 downto 0);
        z     : out std_logic);
end entity;

architecture rtl of vreg is
begin
  process(clk)
  begin
    if rising_edge(clk) then
      q <= d;
    end if;
  end process;

  process(clk, rst_n)
  begin
    if rst_n = '0' then
      qr <= (others => '0');
    elsif rising_edge(clk) then
      qr <= not d;
    end if;
  end process;

  z <= TIE_VAL;
end architecture;
