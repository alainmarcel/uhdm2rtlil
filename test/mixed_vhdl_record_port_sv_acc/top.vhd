-- VHDL wrapper: the inputs are packed into a RECORD port of an
-- intermediate entity (element-wise association `i.d => d`), unpacked
-- there into the SV core's ports, and the outputs come back as a record.
library ieee;
use ieee.std_logic_1164.all;
use work.acc_pkg.all;

entity acc_mid is
  port (clk : in std_logic; i : in acc_in_t; o : out acc_out_t);
end entity;

architecture rtl of acc_mid is
  component acc_core is
    port (clk, clr, en : in  std_logic;
          d            : in  std_logic_vector(7 downto 0);
          acc          : out std_logic_vector(7 downto 0);
          ovf          : out std_logic);
  end component;
begin
  u : acc_core port map (clk => clk, clr => i.clr, en => i.en, d => i.d,
                         acc => o.acc, ovf => o.ovf);
end architecture;

library ieee;
use ieee.std_logic_1164.all;
use work.acc_pkg.all;

entity mixed_vhdl_record_port_sv_acc is
  port (clk, clr, en : in  std_logic;
        d            : in  std_logic_vector(7 downto 0);
        acc          : out std_logic_vector(7 downto 0);
        ovf          : out std_logic);
end entity;

architecture rtl of mixed_vhdl_record_port_sv_acc is
  signal ro : acc_out_t;
begin
  u : entity work.acc_mid
    port map (clk => clk, i.clr => clr, i.en => en, i.d => d, o => ro);
  acc <= ro.acc;
  ovf <= ro.ovf;
end architecture;
