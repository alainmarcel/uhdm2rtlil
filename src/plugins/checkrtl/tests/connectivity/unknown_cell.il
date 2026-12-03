# A cell whose type is not in the design has no port directions.  Its ports
# count as both driver and user, so they raise no finding on their own.
module \unknown_cell
  wire width 4 input 1 \a
  wire width 4 output 2 \y
  wire width 4 \to_box
  wire width 4 \from_box
  attribute \src "unknown_cell.sv:11.1-11.2"
  wire width 4 \lonely
  cell \mystery \u0
    connect \p \to_box
    connect \q \from_box
  end
  connect \to_box \a
  connect \y \from_box
end
