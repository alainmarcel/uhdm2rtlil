-- Clocked processes no single shape names (#2027): the reader cofactors
-- each on its edge.  One output per process.
library ieee;
use ieee.std_logic_1164.all;

-- The edge test inside a function (GhdlGna issue317, PoC's components).
package edge_fn is
  function ite(cond : boolean; value1 : boolean; value2 : boolean) return boolean;
  function registered(signal Clock : std_logic; constant IsRegistered : boolean) return boolean;
end package;

package body edge_fn is
  function ite(cond : boolean; value1 : boolean; value2 : boolean) return boolean is
  begin
    if cond then
      return value1;
    else
      return value2;
    end if;
  end function;

  function registered(signal Clock : std_logic; constant IsRegistered : boolean) return boolean is
  begin
    return ite(IsRegistered, rising_edge(Clock), TRUE);
  end function;
end package body;

library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
use work.edge_fn.all;

entity vhdl_edge_cofactor is
  generic (
    RST_LEVEL : std_logic := '0';
    SYNC_RST  : boolean   := false;
    REG_IN    : boolean   := true;
    REG_OUT   : boolean   := false);
  port (
    clk, rst, aclr, en : in  std_logic;
    a, b               : in  std_logic_vector(3 downto 0);
    q_over             : out std_logic_vector(3 downto 0);  -- async override AFTER the edge if
    q_nest             : out std_logic_vector(3 downto 0);  -- edge if nested under a level test
    q_tmp, p_tmp       : out std_logic_vector(3 downto 0);  -- comb and clocked through one temporary
    q_gen              : out std_logic_vector(3 downto 0);  -- generic reset level, reset in a procedure
    q_var              : out std_logic_vector(3 downto 0);  -- clocked variable, read outside the edge
    q_two, q_keep      : out std_logic_vector(3 downto 0);  -- two flops, one with the override
    q_fn, w_fn         : out std_logic_vector(3 downto 0)); -- the edge in a function: a flop, a wire
end entity;

architecture rtl of vhdl_edge_cofactor is
  signal r_gen, r_nest : std_logic_vector(3 downto 0);
begin
  -- synth179: the reset is a separate `if` after the edge.
  over : process (clk, aclr)
  begin
    if rising_edge(clk) then
      q_over <= a;
    end if;
    if aclr = '1' then
      q_over <= "0000";
    end if;
  end process;

  -- issue2437: the edge under the enable-and-not-reset test, the reset in
  -- its else.
  nest : process (clk, en, rst)
  begin
    if en = '1' and rst = RST_LEVEL then
      if rising_edge(clk) then
        r_nest <= std_logic_vector(unsigned(r_nest) + unsigned(a));
      end if;
    else
      r_nest <= "0001";
    end if;
  end process;
  q_nest <= r_nest;

  -- issue1225: a combinational output and a flop, both through `tmp`.
  tmpp : process (clk, en, a)
    variable tmp : std_logic_vector(3 downto 0);
  begin
    if en = '1' then
      tmp := a;
      p_tmp <= tmp;
    else
      p_tmp <= "0000";
    end if;
    if rising_edge(clk) then
      tmp := b xor a;
      q_tmp <= tmp;
    end if;
  end process;

  -- issue2452: generics settle which reset exists; the reset is a
  -- procedure of the process.
  genp : process (clk, rst)
    procedure perform_reset is
    begin
      r_gen <= "1010";
    end procedure;
  begin
    if not SYNC_RST and (rst = RST_LEVEL) then
      perform_reset;
    elsif rising_edge(clk) then
      if SYNC_RST and (rst = RST_LEVEL) then
        perform_reset;
      else
        r_gen <= a and b;
      end if;
    end if;
  end process;
  q_gen <= r_gen;

  -- issue44: clocked variables with an async reset, and an output computed
  -- from them after the `if`.
  varp : process (clk, aclr)
    variable acc : unsigned(3 downto 0);
    variable t   : unsigned(3 downto 0);
  begin
    if aclr = '1' then
      acc := (others => '0');
      acc(2 downto 1) := "11";
    elsif rising_edge(clk) then
      acc := acc + unsigned(b);
    end if;
    if acc(3) = '1' then
      t := acc + 1;
    else
      t := acc;
    end if;
    q_var <= std_logic_vector(t);
  end process;

  -- Two flops of one edge: only q_two has the async override, q_keep keeps
  -- clocking while aclr is high.
  two : process (clk, aclr)
  begin
    if rising_edge(clk) and en = '1' then
      q_two  <= a;
      q_keep <= b;
    end if;
    if aclr = '1' then
      q_two <= "1111";
    end if;
  end process;

  -- issue317: `registered` is rising_edge(clk) or TRUE, by a generic.
  q_fn <= a xor b when registered(clk, REG_IN);
  w_fn <= a or b  when registered(clk, REG_OUT);
end architecture;
