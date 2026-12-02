# An unpacked array expanded into one wire per element: findings on whole
# elements are grouped into one finding for the array.
module \array
  wire width 8 input 1 \d
  wire width 8 output 2 \y
  wire width 8 \mem[0]
  wire width 8 \mem[1]
  wire width 8 \mem[2]
  wire width 8 \mem[3]
  wire width 8 \mem[4]
  wire width 8 \mem[5]
  wire width 8 \mem[6]
  wire width 8 \mem[7]
  wire width 8 \mem[8]
  wire width 8 \mem[9]
  wire width 8 \mem[10]
  wire width 8 \mem[11]
  wire width 8 \mem[12]
  wire width 8 \mem[13]
  wire width 8 \mem[14]
  wire width 8 \mem[15]
  connect \mem[5] \d
  connect \y \mem[5]
  # elements 8..11 are driven and dropped
  connect \mem[8] 8'00000000
  connect \mem[9] 8'00000000
  connect \mem[10] 8'00000000
  connect \mem[11] 8'00000000
end
