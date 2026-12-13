-- VHDL wrapper: the instruction word is unpacked into a VHDL record and the
-- record repacked (in field order) before it reaches the SV core; the
-- result goes through a second record on the way out.
library ieee;
use ieee.std_logic_1164.all;

entity mixed_vhdl_record_pack_sv_fields is
  port (insn : in  std_logic_vector(15 downto 0);
        rs   : in  std_logic_vector(7 downto 0);
        rd   : out std_logic_vector(7 downto 0);
        wr   : out std_logic);
end entity;

architecture rtl of mixed_vhdl_record_pack_sv_fields is
  component fields_core is
    port (insn : in  std_logic_vector(15 downto 0);
          rs   : in  std_logic_vector(7 downto 0);
          rd   : out std_logic_vector(7 downto 0);
          wr   : out std_logic);
  end component;
  type insn_rec is record
    op  : std_logic_vector(3 downto 0);
    dst : std_logic_vector(3 downto 0);
    imm : std_logic_vector(7 downto 0);
  end record;
  type res_rec is record
    val : std_logic_vector(7 downto 0);
    we  : std_logic;
  end record;
  signal ir  : insn_rec;
  signal res : res_rec;
  signal packed_insn : std_logic_vector(15 downto 0);
begin
  ir.op  <= insn(15 downto 12);
  ir.dst <= insn(11 downto 8);
  ir.imm <= insn(7 downto 0);
  packed_insn <= ir.op & ir.dst & ir.imm;
  u : fields_core port map (insn => packed_insn, rs => rs, rd => res.val, wr => res.we);
  rd <= res.val;
  wr <= res.we;
end architecture;
