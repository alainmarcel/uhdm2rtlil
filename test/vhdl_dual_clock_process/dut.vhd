-- Edge `if`s on two clocks in one process, the dual-clock RAM idiom
-- (GhdlSynth mem02 dpram3, issue1781 simple2_dc): one clocked process per
-- edge, sharing the process's memory variable.  The slice write indexes
-- through a per-activation integer variable (`wa := to_integer(..)`).
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl_dual_clock_process is
  port (
    rclk, wclk : in  std_logic;
    we         : in  std_logic;
    raddr      : in  std_logic_vector(1 downto 0);
    waddr      : in  std_logic_vector(1 downto 0);
    wdat       : in  std_logic_vector(3 downto 0);
    rdat       : out std_logic_vector(3 downto 0);
    vdat       : out std_logic_vector(3 downto 0);
    udat       : out std_logic_vector(3 downto 0));
end entity;

architecture rtl of vhdl_dual_clock_process is
  signal mem : std_logic_vector(15 downto 0);
begin
  -- A vector signal as the memory, sliced through integer variables.
  process (rclk, wclk)
    variable ra : natural;
    variable wa : natural;
  begin
    if rising_edge(rclk) then
      ra := to_integer(unsigned(raddr));
      rdat <= mem(ra * 4 + 3 downto ra * 4);
    end if;
    if rising_edge(wclk) then
      wa := to_integer(unsigned(waddr));
      mem(wa * 4 + 3 downto wa * 4) <= wdat;
    end if;
  end process;

  -- A process variable as the memory, shared by the two edges.
  process (wclk, rclk)
    type ram_t is array (0 to 3) of std_logic_vector(3 downto 0);
    variable store : ram_t;
  begin
    if rising_edge(wclk) then
      if we = '1' then
        store(to_integer(unsigned(waddr))) := wdat;
      end if;
    end if;
    if rising_edge(rclk) then
      vdat <= store(to_integer(unsigned(raddr)));
    end if;
  end process;

  -- A vector VARIABLE as the memory, written by the first edge `if` and
  -- read by the second: a register on wclk that the rclk half reads
  -- (GhdlSynth mem02 dpram5).
  process (wclk, rclk)
    variable wa, ra : natural;
    variable vm : std_logic_vector(15 downto 0);
  begin
    if rising_edge(wclk) then
      wa := to_integer(unsigned(waddr));
      vm(wa * 4 + 3 downto wa * 4) := not wdat;
    end if;
    if rising_edge(rclk) then
      ra := to_integer(unsigned(raddr));
      udat <= vm(ra * 4 + 3 downto ra * 4);
    end if;
  end process;
end architecture;
