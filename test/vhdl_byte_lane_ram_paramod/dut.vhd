-- A byte-lane RAM written from a clocked process through block variables
-- (lbit / mbit), elaborated TWICE: at its generic defaults (the definition)
-- and with other generics (a paramod copy).  The blocking in-flight values of
-- the first block's import leaked into the second one's, which then read
-- wires of the OTHER module: "cross-module wire reference ...
-- thread_comb_if" (GHDL issue1021).
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity byte_ram is
  generic (ROW_BITS : integer := 2;
           WIDTH    : integer := 16);
  port (clk     : in  std_logic;
        rd_addr : in  std_logic_vector(ROW_BITS - 1 downto 0);
        rd_data : out std_logic_vector(WIDTH - 1 downto 0);
        wr_en   : in  std_logic;
        wr_sel  : in  std_logic_vector(WIDTH/8 - 1 downto 0);
        wr_addr : in  std_logic_vector(ROW_BITS - 1 downto 0);
        wr_data : in  std_logic_vector(WIDTH - 1 downto 0));
end entity;

architecture rtl of byte_ram is
  type ram_type is array (0 to 2**ROW_BITS - 1) of std_logic_vector(WIDTH - 1 downto 0);
  signal ram : ram_type := (others => (others => '0'));
begin
  process (clk)
    variable lbit, mbit : integer range 0 to WIDTH - 1;
  begin
    if rising_edge(clk) then
      if wr_en = '1' then
        for i in 0 to WIDTH/8 - 1 loop
          lbit := i * 8;
          mbit := lbit + 7;
          if wr_sel(i) = '1' then
            ram(to_integer(unsigned(wr_addr)))(mbit downto lbit) <= wr_data(mbit downto lbit);
          end if;
        end loop;
      end if;
      rd_data <= ram(to_integer(unsigned(rd_addr)));
    end if;
  end process;
end architecture;

library ieee;
use ieee.std_logic_1164.all;

entity vhdl_byte_lane_ram_paramod is
  port (clk     : in  std_logic;
        a_rd, a_wr : in std_logic_vector(1 downto 0);
        a_we    : in  std_logic;
        a_sel   : in  std_logic_vector(1 downto 0);
        a_wd    : in  std_logic_vector(15 downto 0);
        a_rd_q  : out std_logic_vector(15 downto 0);
        b_rd, b_wr : in std_logic_vector(0 downto 0);
        b_we    : in  std_logic;
        b_sel   : in  std_logic_vector(2 downto 0);
        b_wd    : in  std_logic_vector(23 downto 0);
        b_rd_q  : out std_logic_vector(23 downto 0));
end entity;

architecture rtl of vhdl_byte_lane_ram_paramod is
begin
  ua : entity work.byte_ram
    port map (clk, a_rd, a_rd_q, a_we, a_sel, a_wr, a_wd);
  ub : entity work.byte_ram generic map (ROW_BITS => 1, WIDTH => 24)
    port map (clk, b_rd, b_rd_q, b_we, b_sel, b_wr, b_wd);
end architecture;
