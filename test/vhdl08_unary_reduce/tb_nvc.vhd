-- Testbench: applies 64 input vectors and reports the outputs.
-- nvc --std=2008 -a dut.vhd tb_nvc.vhd -e tb_nvc -r
library ieee;
use ieee.std_logic_1164.all;

entity tb_nvc is
end entity;

architecture sim of tb_nvc is
  type vec_t is array (natural range <>) of std_logic_vector(5 downto 0);
  constant VECS : vec_t := (
    0 => "000000",
    1 => "000001",
    2 => "000010",
    3 => "000011",
    4 => "000100",
    5 => "000101",
    6 => "000110",
    7 => "000111",
    8 => "001000",
    9 => "001001",
    10 => "001010",
    11 => "001011",
    12 => "001100",
    13 => "001101",
    14 => "001110",
    15 => "001111",
    16 => "010000",
    17 => "010001",
    18 => "010010",
    19 => "010011",
    20 => "010100",
    21 => "010101",
    22 => "010110",
    23 => "010111",
    24 => "011000",
    25 => "011001",
    26 => "011010",
    27 => "011011",
    28 => "011100",
    29 => "011101",
    30 => "011110",
    31 => "011111",
    32 => "100000",
    33 => "100001",
    34 => "100010",
    35 => "100011",
    36 => "100100",
    37 => "100101",
    38 => "100110",
    39 => "100111",
    40 => "101000",
    41 => "101001",
    42 => "101010",
    43 => "101011",
    44 => "101100",
    45 => "101101",
    46 => "101110",
    47 => "101111",
    48 => "110000",
    49 => "110001",
    50 => "110010",
    51 => "110011",
    52 => "110100",
    53 => "110101",
    54 => "110110",
    55 => "110111",
    56 => "111000",
    57 => "111001",
    58 => "111010",
    59 => "111011",
    60 => "111100",
    61 => "111101",
    62 => "111110",
    63 => "111111");
  signal v : std_logic_vector(5 downto 0);
  signal r_and : std_logic;
  signal r_or : std_logic;
  signal r_xor : std_logic;
  signal r_nand : std_logic;
  signal r_nor : std_logic;
  signal r_xnor : std_logic;
  signal r_slice : std_logic;
begin
  dut : entity work.vhdl08_unary_reduce port map (v => v, r_and => r_and, r_or => r_or, r_xor => r_xor, r_nand => r_nand, r_nor => r_nor, r_xnor => r_xnor, r_slice => r_slice);
  process
  begin
    for i in VECS'range loop
      v <= VECS(i)(5 downto 0);
      wait for 1 ns;
      report "VEC " & "v=" & to_string(v) & " " & "r_and=" & to_string(r_and) & " " & "r_or=" & to_string(r_or) & " " & "r_xor=" & to_string(r_xor) & " " & "r_nand=" & to_string(r_nand) & " " & "r_nor=" & to_string(r_nor) & " " & "r_xnor=" & to_string(r_xnor) & " " & "r_slice=" & to_string(r_slice);
    end loop;
    wait;
  end process;
end architecture;
