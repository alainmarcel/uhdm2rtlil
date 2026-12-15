-- A process variable that is an array of RECORDS is a memory; a field write
-- `mem(i).d1 := wdat` and a field read `mem(i).f` are partial-word accesses
-- of it (#2090, GhdlSynth mem03 ram01 / ram02).  They were not imported:
-- the memory had no write and no read port.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
entity vhdl_record_mem_field is
  port (clk, wen, wsel : in std_logic;
        raddr, waddr : in std_logic_vector(3 downto 0);
        wdat : in std_logic_vector(7 downto 0);
        wflag : in std_logic_vector(2 downto 0);
        rdat : out std_logic_vector(7 downto 0);
        rflag : out std_logic_vector(2 downto 0));
end entity;
architecture rtl of vhdl_record_mem_field is
  type memdat is record
    d1 : std_logic_vector(7 downto 0);
    f  : std_logic_vector(2 downto 0);
  end record;
  type memtype is array(0 to 15) of memdat;
begin
  process (clk)
    variable mem : memtype;
  begin
    if rising_edge(clk) then
      -- read before the write: the old word, which GHDL's synthesis also gives
      rdat <= mem(to_integer(unsigned(raddr))).d1;
      rflag <= mem(to_integer(unsigned(raddr))).f;
      if wen = '1' then
        if wsel = '1' then
          mem(to_integer(unsigned(waddr))).d1 := wdat;
        else
          mem(to_integer(unsigned(waddr))).f := wflag;
        end if;
      end if;
    end if;
  end process;
end architecture;
