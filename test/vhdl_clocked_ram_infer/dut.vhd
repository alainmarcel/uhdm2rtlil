-- A RAM written from a VHDL clocked process and read concurrently must be
-- ONE memory.  Before import, a VHDL clocked process still has VHDL's
-- shape -- a level event list `(clk)` and the edge as a call, `if
-- rising_edge(clk)` -- so the array prescan classified the process as
-- combinational and expanded the RAM into one register per word: GHDL
-- bug040's 24576 x 8 buffer became 49153 $eq + $mux and proc_mux ran for
-- minutes.  The address is as wide as the array, so every index is in range.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl_clocked_ram_infer is
  port (clk     : in  std_logic;
        wa_en   : in  std_logic;
        wa_addr : in  std_logic_vector(7 downto 0);
        wa_data : in  std_logic_vector(7 downto 0);
        ra_addr : in  std_logic_vector(7 downto 0);
        ra_data : out std_logic_vector(7 downto 0));
end entity;

architecture rtl of vhdl_clocked_ram_infer is
  type ram_type is array (0 to 255) of std_logic_vector(7 downto 0);
  signal ram : ram_type := (others => (others => '0'));
begin
  process (clk)
  begin
    if rising_edge(clk) then
      if wa_en = '1' then
        ram(to_integer(unsigned(wa_addr))) <= wa_data;
      end if;
    end if;
  end process;
  ra_data <= ram(to_integer(unsigned(ra_addr)));
end architecture;
