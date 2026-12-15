-- A parameterless procedure of the process, called from a case arm, writes
-- a process variable (#2091, GhdlGna issue2452 P_Combi).  Its body's `if`
-- went to the process root and the arm kept the value from before the call.
library ieee;
use ieee.std_logic_1164.all;
entity vhdl_proc_call_in_case_arm is
  port (sel, i_bit : in std_logic; d : in std_logic_vector(1 downto 0); a : out std_logic_vector(1 downto 0));
end entity;
architecture rtl of vhdl_proc_call_in_case_arm is
begin
  process(all)
    variable v : std_logic_vector(1 downto 0);
    procedure handle_bit is
    begin
      if i_bit = '1' then
        v(1) := '1';
      end if;
    end handle_bit;
  begin
    v := d;
    case sel is
      when '0' =>
        handle_bit;
      when others =>
        v(0) := '1';
    end case;
    a <= v;
  end process;
end architecture;
