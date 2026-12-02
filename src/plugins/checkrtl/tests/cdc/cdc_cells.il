# Crossings between flip-flop CELLS (as opposed to processes).
module \cdc_cells
  wire input 1 \clk_a
  wire input 2 \clk_b
  wire input 3 \d
  wire output 4 \y_bad
  wire output 5 \y_ok
  wire \a_q
  wire \b_bad
  wire \s1
  wire \s2
  wire $and_y
  # launch flop, clock clk_a
  cell $dff $launch
    parameter \CLK_POLARITY 1
    parameter \WIDTH 1
    connect \CLK \clk_a
    connect \D \d
    connect \Q \a_q
  end
  # CDC: one flop in clk_b, then logic
  cell $dff $bad
    parameter \CLK_POLARITY 1
    parameter \WIDTH 1
    connect \CLK \clk_b
    connect \D \a_q
    connect \Q \b_bad
  end
  cell $and $and1
    parameter \A_SIGNED 0
    parameter \A_WIDTH 1
    parameter \B_SIGNED 0
    parameter \B_WIDTH 1
    parameter \Y_WIDTH 1
    connect \A \b_bad
    connect \B \d
    connect \Y $and_y
  end
  connect \y_bad $and_y
  # fine: two flops back to back in clk_b
  cell $dff $sync1
    parameter \CLK_POLARITY 1
    parameter \WIDTH 1
    connect \CLK \clk_b
    connect \D \a_q
    connect \Q \s1
  end
  cell $dff $sync2
    parameter \CLK_POLARITY 1
    parameter \WIDTH 1
    connect \CLK \clk_b
    connect \D \s1
    connect \Q \s2
  end
  connect \y_ok \s2
end
