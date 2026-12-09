-- A VHDL-only design: an asynchronously reset counter with enable, a
-- synchronous register, concurrent logic, and the VHDL-specific
-- expressions read_uhdm has to lower: a record field slice, a slice of an
-- array element indexed through numeric_std, aggregates with range
-- choices, and the numeric_std conversions.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl_counter is
  generic (W : natural := 4);
  port (clk   : in  std_logic;
        rst   : in  std_logic;
        en    : in  std_logic;
        a     : in  std_logic_vector(W - 1 downto 0);
        b     : in  std_logic_vector(W - 1 downto 0);
        cnt   : out std_logic_vector(W - 1 downto 0);
        q     : out std_logic_vector(W - 1 downto 0);
        y     : out std_logic_vector(W - 1 downto 0);
        sel_o : out std_logic_vector(W - 1 downto 0);
        v     : in  std_logic_vector(7 downto 0);
        i     : in  std_logic_vector(1 downto 0);
        rf    : out std_logic_vector(3 downto 0);
        el    : out std_logic_vector(3 downto 0);
        ag    : out std_logic_vector(7 downto 0);
        sw    : out std_logic_vector(11 downto 0);
        uw    : out std_logic_vector(11 downto 0);
        un    : out std_logic_vector(4 downto 0);
        ti    : out std_logic_vector(5 downto 0));
end entity;

architecture rtl of vhdl_counter is
  type rec_t is record
    f : std_logic_vector(7 downto 0);
    g : std_logic;
  end record;
  type arr_t is array (0 to 3) of std_logic_vector(7 downto 0);
  constant MASK : std_logic_vector(7 downto 0) := (7 downto 4 => '1', others => '0');
  signal cnt_r : unsigned(W - 1 downto 0);
  signal r     : rec_t;
  signal arr   : arr_t;
  signal agg   : std_logic_vector(7 downto 0);
begin
  process(clk, rst)
  begin
    if rst = '1' then
      cnt_r <= (others => '0');
    elsif rising_edge(clk) then
      if en = '1' then
        cnt_r <= cnt_r + 1;
      end if;
    end if;
  end process;

  process(clk)
  begin
    if rising_edge(clk) then
      q <= a xor b;
    end if;
  end process;

  cnt   <= std_logic_vector(cnt_r);
  y     <= a and b;
  sel_o <= a when en = '1' else b;

  r.f    <= v;
  r.g    <= v(0);
  arr(0) <= v;
  arr(1) <= not v;
  arr(2) <= v(3 downto 0) & v(7 downto 4);
  arr(3) <= (others => '1');
  rf     <= r.f(5 downto 2);
  el     <= arr(to_integer(unsigned(i)))(3 downto 0);
  agg    <= (7 downto 6 => v(0), others => v(1));
  ag     <= MASK xor agg;
  -- (a NARROWING resize of a signed value is left out: GHDL's synthesis
  -- truncates it, while numeric_std -- and GHDL's own simulator -- keep
  -- the sign bit, as read_uhdm does)
  sw     <= std_logic_vector(resize(signed(v), 12));
  uw     <= std_logic_vector(resize(unsigned(v), 12));
  un     <= std_logic_vector(resize(unsigned(v), 5));
  ti     <= std_logic_vector(to_unsigned(to_integer(unsigned(i)) + 5, 6));
end architecture;
