# Multiple drivers seen through aliases, and drivers that may share a net.
module \multi_net
  wire width 4 input 1 \a
  wire input 2 \en
  wire width 8 output 3 \flat
  wire width 4 \flat[0]
  wire width 4 \flat[1]
  wire output 4 \bus
  wire output 5 \tied
  wire width 2 $pair
  # MULTI: element 1 of the array is written under its element name ...
  cell $not $n1
    parameter \A_SIGNED 0
    parameter \A_WIDTH 4
    parameter \Y_WIDTH 4
    connect \A \a
    connect \Y \flat[1]
  end
  # ... and again under the flat name: the two names are one net
  cell $not $n2
    parameter \A_SIGNED 0
    parameter \A_WIDTH 4
    parameter \Y_WIDTH 4
    connect \A \a
    connect \Y \flat [7:4]
  end
  # fine: element 0 is written once, under its element name
  cell $not $n3
    parameter \A_SIGNED 0
    parameter \A_WIDTH 4
    parameter \Y_WIDTH 4
    connect \A \a
    connect \Y \flat[0]
  end
  connect \flat[0] \flat [3:0]
  connect \flat[1] \flat [7:4]
  # fine: two tri-state buffers on one net
  cell $tribuf $t1
    parameter \WIDTH 1
    connect \A \a [0]
    connect \EN \en
    connect \Y \bus
  end
  cell $tribuf $t2
    parameter \WIDTH 1
    connect \A \a [1]
    connect \EN \a [2]
    connect \Y \bus
  end
  # MULTI: two output bits of ONE cell shorted together
  cell $not $n4
    parameter \A_SIGNED 0
    parameter \A_WIDTH 2
    parameter \Y_WIDTH 2
    connect \A \a [1:0]
    connect \Y $pair
  end
  connect \tied $pair [0]
  connect \tied $pair [1]
end
