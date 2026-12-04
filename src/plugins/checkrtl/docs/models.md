# checkrtl: Models of black boxes

[Back to the checkrtl README](../README.md)

A vendor primitive or a generated core is a black box to `checkrtl`: a clock
crossing into one is not seen, and a clock that goes through one is lost.
`checkrtl_models` gives such a block a small plain-RTL model, read in place
of the black box. The rules need no change: they work on the model as on the
rest of the design.

The idea, the first models and their tests are from the `checkrtl_models`
library of [wireguard-fpga](https://github.com/chili-chips/wireguard-fpga)
(Chili.CHIPS*ba, BSD-3-Clause), proposed in
[YosysHQ/yosys#6565](https://github.com/YosysHQ/yosys/issues/6565); their license
is in [`LICENSE.models`](../LICENSE.models).

- [Use](#use)
- [Built-in models](#built-in-models)
- [A library of your own (-dir)](#a-library-of-your-own--dir)
- [Blocks with one clock (-one-clock)](#blocks-with-one-clock--one-clock)
- [Writing a model](#writing-a-model)

## Use

Run it after the design is read and before `hierarchy`:

```
yosys -m build/checkrtl.so -p "read_verilog -sv top.sv; checkrtl_models; hierarchy -check -top top; checkrtl"
```

Every cell type the design instantiates and has no description of (no
module, or a module with the `blackbox` attribute) is looked up, in this
order:

1. a `-one-clock` option for it;
2. a file `<name>.sv` or `<name>.v` in a `-dir` directory;
3. the built-in models.

A block with none of these stays a black box. The command prints what it
read:

```
  BUFGMUX                  built-in model BUFGMUX
  DSP48E1                  a clocked shell, clock CLK
  2 black boxes given a model.
```

`checkrtl` itself never modifies the design; `checkrtl_models` does, and that
is its purpose. The models are for checking only, never for synthesis or
simulation: run it in a script of its own, not in the one that builds the
design.

| option | what |
|---|---|
| `-dir <directory>` | a directory of models, one file per black box. May be repeated; the first directory that has the file wins, before the built-in models. |
| `-one-clock <module> <clock port>` | make a clocked shell of a black box with one clock. May be repeated. |
| `-one-clock-file <file>` | the same from a file: one `<module> <clock port>` per line, `#` starts a comment. |
| `-no-builtin` | do not use the built-in models. |
| `-list` | list the built-in models and stop. |
| `-write <directory>` | write the built-in models as files and stop: a start for a library of your own. |
| `-expect <n>` | fail unless exactly `<n>` black boxes were given a model. |

## Built-in models

| block | what the model makes visible |
|---|---|
| `BUFGMUX` | the output has the clocks of both inputs; a select from another clock is a finding |
| `BUFGMUX_CTRL` | the output has the clocks of both inputs; its select may come from any clock |
| `ODDR` | data or enable from another clock; an asynchronous set or reset made in logic |
| `STARTUPE2` | `EOS` comes from the configuration clock: used without a synchronizer it is a finding |

Clock buffers (`BUFG`, `IBUFGDS`, `CC_BUFG`, `SB_GB` ...) need no model: the
checker follows a clock through them by itself (`-clock-buffers`). A block
that makes clocks (a PLL) is best left a black box: each of its outputs is
then a clock of its own.

The difference between the two multiplexers is the point of having models.
`BUFGMUX` switches on its clock enables, and a select that changes inside
their setup window can glitch the output clock: the model samples the select
with no synchronizer, so a select from another clock is a `cdc` finding.
`BUFGMUX_CTRL` is the one whose select "can switch anytime without causing a
glitch" (UG472): its model has two flops on the select, which stand for that
guarantee, and the same select is accepted.

## A library of your own (`-dir`)

```
checkrtl_models -dir my_models -dir vendor_models
```

One file `<module>.sv` (or `.v`) per black box, with the ports and the
parameters of the block: an instance sets them as it does on the real one.
The file may hold helper modules too. A model in a directory replaces the
built-in one of the same name. `checkrtl_models -write my_models` writes the
built-in ones there to start from.

## Blocks with one clock (`-one-clock`)

A block all of whose pins belong to one clock (a DSP block, a core that was
generated or is only available as a netlist) needs no hand-written model:

```
checkrtl_models -one-clock DSP48E1 CLK -one-clock my_core clk_i
```

The design must hold a declaration of the block (a module with the
`blackbox` attribute, as vendor libraries and stub generators provide). It
becomes a clocked shell made from its ports: every input bit is captured by a
flop of that clock, and every output bit comes from one. What goes on in
between is not modeled: each output follows all the inputs. An input from
another clock is then a crossing like any other, and an output is a signal of
that clock. The parameters of the instances are dropped, since the shell has
the ports of the declaration as they stand.

## Writing a model

A good model, in the words of the people who wrote the first ones:

- samples every pin with the clock that samples it in the real block, and
  only then uses it;
- adds no synchronizer the block does not have: a crossing at its pins must
  stay a finding. The exception is a pin the vendor guarantees for any clock,
  as the select of `BUFGMUX_CTRL`;
- crosses between its own clocks only from a flop, through two flops;
- holds a clock enable in a latch that is open while the clock is low, not
  in a falling-edge flop: with flops the model gets `clkgate` and `clkedge`
  findings of its own, with latches none;
- leaves out everything that changes no clock and no reset, and says so in
  its header.

Give each model a test: a small design with the finding it must show, and
one it must not (`tests/models/`).
