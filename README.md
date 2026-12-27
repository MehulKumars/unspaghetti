<p align="center"><img src="Resources/Icon128.png" width="96" alt=""></p>
<h1 align="center">Unspaghetti</h1>
<p align="center">Turns spaghetti Blueprints into readable ones, without touching the logic.<br>Unreal Engine 5 editor plugin. Free, MIT.</p>

**Before**

![A player Blueprint placed in a plain grid, the way a script or an AI tool places nodes](docs/before.svg)

**After**

![The same Blueprint: one titled box per event, wires on lanes](docs/after.svg)

91 nodes, 114 wires. Wires hidden behind nodes: 98 before, 0 after. Crossings: 1,822 before, 43 after. Both pictures are drawn by the test tool in this repository from an [invented example](Tests/Examples/make_example.py); they are not screenshots of the editor.

## What it does

- **Places the nodes.** Execution runs left to right in straight rows. Values stand under the step that reads them. Nothing overlaps.
- **Draws titled boxes.** One per event ("On start", "Every frame", "Player input"), one per output of a Sequence or Switch, and a red one for nodes that no event reaches.
- **Leads wires round the nodes.** A wire that would run behind a node takes a free lane instead. Lanes are only drawn. No reroute nodes are added to your Blueprint.
- **Follows a wire for you.** Select a node: its wires stand out, all others fade.
- **Keeps your comment boxes.** They are fitted round their nodes again and their text is never changed. Write `[Lock]` in a comment and everything inside keeps its arrangement.

## What it never does

It changes positions and comment boxes, and nothing else. No node is added to the logic, removed, replaced or rewired.

You do not have to take that on trust:

1. Before and after every tidy it compares every node, pin, value and connection. If anything differs, the tidy is taken back and you are told what differed.
2. One tidy is one undo step.
3. The layout from before each tidy is kept in `Saved/Unspaghetti`, so you can put it back days later.
4. With `-Deep`, the command line compiles the Blueprint before and after and compares the bytecode.

Graphs in which the position of a node has a meaning, such as Behavior Trees, are left alone.

## Status

| | |
|---|---|
| Layout engine | 0.1, with property tests on random graphs, run on Windows and Linux for every change |
| Compiles with | UE 5.5.4 and UE 5.9 on Windows |
| Used inside the editor | **Not tested yet.** Try it on a copy of your project first |
| Other 5.x versions | Not built yet. The code avoids version-specific calls where it can; reports are welcome |

## Install

1. Copy this repository to `YourProject/Plugins/Unspaghetti`.
2. **C++ project:** open the project and let Unreal build the plugin.
   **Blueprint-only project:** build it once with the engine you use, then copy the result into `Plugins`:

   ```
   "C:\Program Files\Epic Games\UE_5.5\Engine\Build\BatchFiles\RunUAT.bat" BuildPlugin -Plugin="C:\path\to\Unspaghetti.uplugin" -Package="C:\out\Unspaghetti" -TargetPlatforms=Win64
   ```

It is an editor plugin and is not part of a packaged game.

## Use

Open a Blueprint and press the **Unspaghetti** button in the toolbar. The arrow beside it opens the menu.

| Action | Shortcut |
|---|---|
| Tidy the open graph | Ctrl+Alt+T |
| Tidy the selected nodes, leave the rest | Ctrl+Alt+Shift+T |
| Tidy one event and everything connected to it | menu, or right-click a node |
| Tidy the whole Blueprint | menu |
| Check: a [score from 0 to 100](docs/SCORE.md), changes nothing | menu |
| Outline: list of events and sections, click to jump there | menu |
| Wires on lanes, on or off | Ctrl+Alt+L |
| Save a picture of the whole graph as PNG | menu |
| Put the old layout back | menu |

Shortcuts can be changed in Editor Preferences > Keyboard Shortcuts.

## Options

Editor Preferences > Plugins > Unspaghetti

| Group | What you can set |
|---|---|
| Spacing | gap between steps, gap between branches, longest row, number of columns, grid |
| Boxes | event boxes, step boxes and how deep, smallest step box, box for nodes that never run, keep my comments, lock word, seven colours |
| Wires | off, curved lanes or straight lanes; only hidden wires or every wire; lane distance, corner radius, follow the selection |
| Safety | logic check, keep old layouts and how many |

## For scripts and AI tools

Let your tool tidy up after itself. Editor Python:

```python
import unreal
bp = unreal.load_asset("/Game/Blueprints/BP_Player")
for report in unreal.UnspaghettiLibrary.tidy_blueprint(bp):
    print(report.message)
```

Command line, for many Blueprints or a build server:

```
UnrealEditor-Cmd Project.uproject -run=Unspaghetti -Path=/Game/Blueprints -Report=C:/scores.csv
UnrealEditor-Cmd Project.uproject -run=Unspaghetti -Path=/Game/Blueprints -Apply -Deep -Save
```

`-Assets=` takes single assets and `-List=` a text file with one asset per line. The first line above only measures. The second tidies, compares the bytecode and saves the Blueprints that passed. The exit code is 1 when a check failed. Without a window the sizes of nodes are estimated, so the result is a little less exact than in the editor.

## Speed

The layout engine alone, one thread, on a laptop with a Ryzen 7 250, on 759 graphs exported from a real project (25,262 nodes, 30,804 wires, estimated node sizes):

| | Before | After |
|---|---|---|
| Overlapping pairs of nodes | 2,242 | 0 |
| Wires hidden behind nodes | 12,876 | 379 |
| Crossings | 116,585 | 31,204 |
| Average score | 68 | 98 |

All 759 graphs took about 5 seconds, the largest one (1,322 nodes) about 1 second. That project is private, so you cannot repeat this exact run; `unspaghetti_tool` measures any graph you export yourself.

## Limits

- In very dense graphs some wires still pass behind a node (379 of 30,804 above).
- Tidying twice gives the same picture in 756 of those 759 graphs. In the other three some nodes move again.
- Nodes that already overlap inside a `[Lock]` comment stay that way.
- Lanes are visible only to people who have the plugin. Everybody else sees the normal curves, with the new positions and boxes.
- Event graphs, functions and macros only. No materials, Niagara or animation state machines yet.

## Build and test the engine without Unreal

```
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release
build/Release/unspaghetti_tool Tests/Examples/player.txt svg=.
```

`Source/UnspaghettiCore` is plain C++17 without any Unreal types. `Source/UnspaghettiEditor` reads a graph, hands it to the engine and applies the result.

## Other tools

They solve overlapping problems and may suit you better: [Blueprint Assist](https://blueprintassist.github.io/), [Graph Formatter](https://github.com/howaajin/graphformatter), [Graph Tidy for Vinnie](https://github.com/professor-vincent/graph-tidy-for-vinnie), [Graph Tamer](https://forums.unrealengine.com/t/whitetail-studios-graph-tamer-free-graph-organiser-plugin/2860966), [Flowsmith](https://forums.unrealengine.com/t/pieria-software-flowsmith-blueprint-formatter-auto-layout/2876087). No comparison test has been run, so this page makes no claim about which is better.

## License

[MIT](LICENSE)
