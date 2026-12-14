# Nymbolator

A small, fast desktop viewer that turns a VHDL project into navigable block diagrams. Point it at a folder and it works out the hierarchy, draws every level as blocks and wires, and lets you walk through the design the way you would read the code. It is aimed at studying other people's designs and reviewing your own.

It only reads: it never modifies, moves or runs anything in the project, and it never touches the network.

![An up-counter with input synchronisers: the instance selected, its generics and ports in the details panel, its code on the right](docs/upcounter.png)

> **Beta.** This is the second life of Nymbolator. The alpha (a C tool that rendered one VHDL file to SVG) lives on in the `v0.1.0-alpha` tag. The beta is a rewrite in C++20/Qt 6, built spec-first, with full test coverage and hard performance budgets.

## What it does

- **Whole projects, not single files.** Open a folder (or drop it on the window). Every `.vhd`/`.vhdl` file is parsed, entities are bound to architectures and components, the top entity is inferred (you can pick another one), and Xilinx `.xci` IP cores show up as black boxes with their parameters.
- **Every level as a diagram.** Instances, processes and concurrent assignments are drawn as blocks, and ports and signals as wires. Bus widths and generics are evaluated when possible. `for/if/case … generate` and `block` statements are drawn as groups.
- **Big designs stay readable.** In levels with more than 20 blocks, generate groups start folded into a single box with one pin per signal that crosses it. Double-click (or Enter) unfolds them. When zoomed out, pin and net labels make way for block names drawn at screen size.
- **Follow a signal.** Click a wire to see who **writes** it and who **reads** it, and the **path** it takes through every level of the hierarchy, with its name at each level. Entering a block with a signal selected keeps it selected inside.
- **State machines.** Processes that implement an FSM are tagged. Their details list every transition with its condition, and entering one shows the state diagram.
- **Source next to the drawing.** Selecting anything scrolls the syntax-coloured code panel to its declaration.
- **Navigation.** Breadcrumbs, a hierarchy tree, back and forward, search in the current level or in the whole design, and a top-entity selector.
- **Clock and reset as labels.** `clk`/`rst`-like nets with many ends are drawn as named stubs instead of wires across the whole diagram (Ctrl+G brings the wires back).
- **Live reload** when files change on disk, and **export** of the current level to PNG or PDF.
- **Themes**: Light, Dark, Monokai, KiCad, KiCad dark, plus your own.
- **Dockable panels** for the hierarchy, details and code.

| | |
|---|---|
| ![A signal selected: writers, readers and its path](docs/signal.png) | ![The JTAG TAP state machine of neorv32's debug transport module](docs/fsm.png) |
| ![KiCad theme, a process with its state machine](docs/kicad.png) | |

*Screenshots: the up-counter exercise from [VHDL_at_University](https://github.com/rhyloo/VHDL_at_University), and [neorv32](https://github.com/stnolting/neorv32) (BSD-3-Clause), opened straight from its `rtl/core` folder.*

## Build

Ubuntu 22.04 or equivalent:

```sh
sudo apt install clang-14 clang-tidy-14 llvm-14 cmake qt6-base-dev libstdc++-12-dev
cmake -B build -DCMAKE_CXX_COMPILER=clang++
cmake --build build
```

The optimised binary is built by the test run (see below) at `build/_release/nymbolator`. The only runtime dependency is Qt 6 (Core, Gui, Widgets).

## Test

```sh
ctest --test-dir build --output-on-failure
```

One command builds and runs everything:
- the unit and UI tests (Qt Test, offscreen);
- 100 % line, function, region and branch coverage;
- clang-tidy;
- the tests again under ASan, UBSan and LSan, plus 60 s of parser fuzzing;
- the performance budgets on a release build.

A 10-minute fuzzing run: `cmake --build build --target fuzz_long`.

Budgets, all enforced by `ctest`:

| | Limit |
|---|---|
| Stripped binary | ≤ 256 KiB |
| Load to first painted diagram (test fixture) | ≤ 150 ms |
| Any frame while navigating, zooming or panning | ≤ 16 ms |
| Extra memory over an empty Qt window | ≤ 8 MiB |

## Use

Open a folder (Ctrl+Shift+O) or a file (Ctrl+O), drag them onto the window, or pass a path as the first argument.

| Action | How |
|---|---|
| Zoom / pan / fit | Mouse wheel / drag the background / Ctrl+0 |
| Select | Click a block or a wire; Tab / Shift+Tab cycle through blocks |
| Enter a block, fold or unfold a group | Double-click or Enter |
| Up one level | Backspace, or click a breadcrumb |
| Back / forward | Alt+← / Alt+→, or the mouse side buttons |
| Find in this level / in the whole design | Ctrl+F, then Enter / Shift+Enter |
| Clock and reset as wires | Ctrl+G |
| Export PNG or PDF | Ctrl+E |
| Reload | F5 (also automatic when files change) |

### Your own themes

Drop `.ini` files in `~/.config/nymbolator/themes/`. Each one starts from a built-in theme and overrides any colour as `#RRGGBB`:

```ini
name = Mine
base = dark
bus = #FF00FF
hi = #00E0A0
```

Colour keys: `canvas frame blockFill blockHead blockBorder blockText pinText ipFill ipHead ipBorder ipText groupBorder groupText bit bus warn hi hiText keyword comment literal`.

## Feedback

This is a beta, and feedback from real designs is what it needs most. Open an issue with the project (or the snippet) that draws badly, and say what you expected to see.

## License

MIT. The test fixture `tests/fixtures/OV7670_ArtyA7` comes from vogma/OV7670_ArtyA7, also MIT (see its `LICENSE`).
