# `connect` between two wires is an alias, in whichever direction it is written.
# This is how uhdm2rtlil lays out an unpacked array: a flat wire plus one wire
# per element, tied by `connect \\elem \\flat [slice]` even when the element is
# the side that is written.
module \alias
  wire width 4 input 1 \a
  wire width 8 output 2 \flat
  wire width 4 \flat[0]
  wire width 4 \flat[1]
  wire width 4 \copy
  wire width 4 \view
  # element 1 is written; its value reaches the output through the alias
  cell $not $n1
    parameter \A_SIGNED 0
    parameter \A_WIDTH 4
    parameter \Y_WIDTH 4
    connect \A \a
    connect \Y \flat[1]
  end
  connect \flat[0] \flat [3:0]
  connect \flat[1] \flat [7:4]
  # `copy` is a second name of `a` that nobody reads: unused
  connect \copy \a
  # `view` is a second name of flat[7:4], written the other way round: unused too
  connect \flat [7:4] \view
end
