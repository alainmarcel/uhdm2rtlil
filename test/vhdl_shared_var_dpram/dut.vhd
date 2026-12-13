-- A true dual-port RAM: one shared variable written from two clocked
-- processes in two clock domains (GhdlSynth synth109 ram2, uhdm2rtlil
-- #2036).  It must be ONE memory with a write port per process, not
-- per-element registers driven by both.  Each port owns half of the
-- memory ('0' & addr_a, '1' & addr_b): two processes sharing a variable at
-- one address in the same instant is a race in VHDL itself, and GHDL 4.1
-- and 7 resolve it differently.  Read-first, because GHDL 4.1's Verilog
-- drops the write-through of a variable written then read in one edge.
library ieee;
use ieee.std_logic_1164.all;

entity vhdl_shared_var_dpram is

  generic (
    WIDTH      : integer := 4;
    SIZE       : integer := 8;
    ADDRWIDTH  : integer := 3
    );

  port (
    clk_a   : in  std_logic;
    clk_b   : in  std_logic;
    en_a    : in  std_logic;
    en_b    : in  std_logic;
    we_a    : in  std_logic;
    we_b    : in  std_logic;
    addr_a  : in  std_logic_vector(ADDRWIDTH-2 downto 0);
    addr_b  : in  std_logic_vector(ADDRWIDTH-2 downto 0);
    di_a    : in  std_logic_vector(WIDTH-1 downto 0);
    di_b    : in  std_logic_vector(WIDTH-1 downto 0);
    do_a    : out std_logic_vector(WIDTH-1 downto 0);
    do_b    : out std_logic_vector(WIDTH-1 downto 0)
    );

end vhdl_shared_var_dpram;

library ieee;
use ieee.std_logic_unsigned.all;
use ieee.std_logic_arith.all;

architecture behavioral of vhdl_shared_var_dpram is
  type ramType is array (0 to SIZE-1) of std_logic_vector(WIDTH-1 downto 0);
  shared variable ram : ramType := (others => (others => '0'));
begin
  process (clk_a)
  begin
    if rising_edge(clk_a) then
      if en_a = '1' then
        do_a <= ram(conv_integer('0' & addr_a));
        if we_a = '1' then
          ram(conv_integer('0' & addr_a)) := di_a;
        end if;
      end if;
    end if;
  end process;

  process (clk_b)
  begin
    if rising_edge(clk_b) then
      if en_b = '1' then
        do_b <= ram(conv_integer('1' & addr_b));
        if we_b = '1' then
          ram(conv_integer('1' & addr_b)) := di_b;
        end if;
      end if;
    end if;
  end process;
end behavioral;
