# Signals assigned only in an `initial` block have a power-up value and no
# driver.  This is the form read_uhdm emits: a process with a `sync init` rule.
# (read_verilog emits an initial block as an ordinary always-active process,
# which cannot be told apart from a constant driver.)
module \initonly
  wire width 4 input 1 \a
  wire width 4 output 2 \y
  wire width 4 output 3 \k
  wire width 4 \seed
  wire width 4 \nothing
  wire width 4 $sum
  # initial begin seed = 9; k = 3; end
  process $proc$initial
    sync always
    sync init
      update \seed 4'1001
      update \k 4'0011
  end
  # y = a + seed + nothing
  cell $add $add1
    parameter \A_SIGNED 0
    parameter \A_WIDTH 4
    parameter \B_SIGNED 0
    parameter \B_WIDTH 4
    parameter \Y_WIDTH 4
    connect \A \a
    connect \B \seed
    connect \Y $sum
  end
  cell $add $add2
    parameter \A_SIGNED 0
    parameter \A_WIDTH 4
    parameter \B_SIGNED 0
    parameter \B_WIDTH 4
    parameter \Y_WIDTH 4
    connect \A $sum
    connect \B \nothing
    connect \Y \y
  end
end
