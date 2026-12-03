# An unpacked array expanded into one wire per element: findings on whole
# elements are grouped into one finding for the array.
module \array
  wire width 8 input 1 \d
  wire width 8 output 2 \y
  attribute \src "array.sv:11.1-11.2"
  wire width 8 \mem[0]
  attribute \src "array.sv:12.1-12.2"
  wire width 8 \mem[1]
  attribute \src "array.sv:13.1-13.2"
  wire width 8 \mem[2]
  attribute \src "array.sv:14.1-14.2"
  wire width 8 \mem[3]
  attribute \src "array.sv:15.1-15.2"
  wire width 8 \mem[4]
  attribute \src "array.sv:16.1-16.2"
  wire width 8 \mem[5]
  attribute \src "array.sv:17.1-17.2"
  wire width 8 \mem[6]
  attribute \src "array.sv:18.1-18.2"
  wire width 8 \mem[7]
  attribute \src "array.sv:19.1-19.2"
  wire width 8 \mem[8]
  attribute \src "array.sv:20.1-20.2"
  wire width 8 \mem[9]
  attribute \src "array.sv:21.1-21.2"
  wire width 8 \mem[10]
  attribute \src "array.sv:22.1-22.2"
  wire width 8 \mem[11]
  attribute \src "array.sv:23.1-23.2"
  wire width 8 \mem[12]
  attribute \src "array.sv:24.1-24.2"
  wire width 8 \mem[13]
  attribute \src "array.sv:25.1-25.2"
  wire width 8 \mem[14]
  attribute \src "array.sv:26.1-26.2"
  wire width 8 \mem[15]
  connect \mem[5] \d
  connect \y \mem[5]
  # elements 8..11 are driven and dropped
  connect \mem[8] 8'00000000
  connect \mem[9] 8'00000000
  connect \mem[10] 8'00000000
  connect \mem[11] 8'00000000
end
