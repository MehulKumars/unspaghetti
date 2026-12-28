# Tests and limits

Last updated 28 December 2026, version 0.1.0.

## What is tested

| | How |
|---|---|
| Layout engine | rules on random graphs for every change, 759 real graphs measured |
| UE 5.5.4 on Windows | the 98 Blueprints of a real game, first on copies, then on the originals: tidy, undo, redo, old layouts, logic check, pictures, drawn lanes ([result](#one-real-project)) |
| UE 5.9 on Windows | 518 Blueprints that ship with it: tidy, undo, redo, old layouts, logic check, pictures, saving and loading again ([result](#blueprints-that-ship-with-ue-59)) |
| Commands, shortcuts, outline, tidying while you work | an automatic test in the editor, in 5.5.4 and 5.9 |
| Materials, Niagara, Sound Cues, MetaSounds | an automatic test in their own editors: 6 materials, 2 Niagara modules, 2 Sound Cues, 1 MetaSound (5.9). The 955 graphs of the Niagara scripts of UE 5.9 are measured in the layout engine |
| Animation Blueprints | tidied on the command line in 5.9, lanes checked in the editor of 5.5.4 and 5.9 |
| Command line | in 5.5.4 and 5.9 |

Not built yet: UE 5.0 to 5.4, 5.6 to 5.8, and the editors for Mac and Linux. On one of these, build from source and try it on a copy of a few Blueprints first.

The editor uses the real size of every node. The command line and the 759 graphs below use estimated sizes.

### One real project

76 Blueprints, 126 graphs, 14,804 nodes, tidied and saved in UE 5.5.4. 22 more were neat already and left alone.

| | Before | After, with lanes | After, without the plugin |
|---|---|---|---|
| Overlapping nodes | 1,442 | 0 | 0 |
| Wires hidden behind nodes | 9,546 | 481 | 4,481 |

Loaded again from disk by a freshly started editor, all 76 had the same nodes, pins, values, connections and hand-written comments. Their compiled code, compared by what runs after what: 10 byte for byte the same, 48 with the same steps in the same order, 18 with independent calculations in another order (see [by design](#by-design)).

### Blueprints that ship with UE 5.9

518 Blueprints with 1,978 graphs, from Epic's templates and from the engine. No game was opened in 5.9.

| | Result |
|---|---|
| Logic check, every node, pin, value and connection | the same in all 1,978 graphs |
| Compiled code, compared by what runs after what | 442 Blueprints byte for byte the same, 47 with the same steps in the same order, 29 with independent calculations in another order |
| The 230 of the templates, saved and loaded again by a freshly started editor | the same nodes, pins, values, connections and hand-written comments in all 744 graphs |
| The 100 largest, in the editor window: tidy, undo, redo, old layout back | right in all 100 |
| Nodes on top of each other | 602 before, 0 after |
| Wires hidden behind nodes, of 48,544 | 4,663 before, 444 after |

What these tests found is fixed and listed in the [changelog](../CHANGELOG.md).

## Known limits, measured

On 759 graphs of one private project (25,262 nodes, 30,804 wires):

| | Before | After | What is left |
|---|---|---|---|
| Wires hidden behind nodes | 12,876 | 297 | about 1 in 100, nearly all in very dense graphs |
| Crossings | 116,585 | 28,077 | a value that many steps read still crosses a lot |
| Overlapping nodes | 2,242 | 0 | only inside `[Lock]` boxes, which are left alone |

- **A second tidy can move nodes.** In 1 of the 759 graphs, 41 of its 791 nodes: a hand-made box round events of different kinds had to let go of some of them, and only the second tidy knows that.
- **30 of 221 hand-made boxes** no longer hold all of their nodes, because the nodes ended up in different places.
- **A long comment between two close rows can lose a part of its text** behind the node below it. In 1,978 graphs that ship with UE 5.9 this happens to 93 of 1,958 hand-made boxes; before the tidy it was 26.
- **Very large graphs take a moment.** 1,322 nodes: 0.4 seconds. A random graph with 1,842 nodes and 2,783 wires: 2.3 seconds, and 341 of its wires stayed hidden.

## By design

- **Lanes need the plugin.** They are drawn, not stored. A colleague without the plugin sees the new positions and boxes, but normal curves. If that matters, put in reroute points.
- **Reroute points are real nodes.** On the 759 graphs it takes 9,895 of them for 5,856 wires. They are only put into Blueprints. Wires of delegates and of pins without a type get none.
- **Reroute points can change an order that rarely matters.** Unreal follows connections in the order in which they were made. When one output feeds two values and both of them change something, for example two "Random Float in Range from Stream" on one stream, they can swap places. The same happens when you double-click a wire by hand. `-Deep` compares the programs and shows it.
- **A graph with two or more input events gets no reroute points.** The compiler takes reroute nodes out again and closes the gaps with the events it has made for the keys, the last one first. That can change the order in which the keys are bound, wherever the reroute nodes stand. It depends on the other nodes: three simple keys kept their order in a test, a player character with Enhanced Input did not. The same happens with reroute nodes put in by hand too. The message says so, and the graph gets positions and boxes only. Functions are lists of their own and get their points. To have points everywhere, switch off **Keep Order**.
- **A graph with a step that reads two random numbers gets no reroute points** either, because the two could swap.
- **In a few graphs, new boxes change the order of independent calculations.** Unreal's compiler puts all event graphs into one list of nodes, takes out what is not needed and closes each gap with the last node of the list. Every comment box is such a gap, also one drawn by hand. The plugin goes through the same steps for every place in the list and puts its boxes where they change nothing. Where no such place exists, blocks can end up elsewhere, and values that do not need each other can be worked out in another order. The result is the same, with two exceptions: two random numbers that are read by the same step, and [input events that can answer at the same time](HOW_IT_WORKS.md#the-same-program), can swap. A graph in which that could happen gets no new boxes, and the message says so.
- **A tidy cannot know what your own C++ does.** A pure function written in C++ that changes something, or draws a random number without "Random" in its name, is not recognised.
- **`-Deep` is a check of its own, not part of every tidy,** because compiling a big Blueprint takes seconds.
- **It does not make a graph smaller.** Nothing is moved into functions, no node is copied or removed. A graph that does too much still does too much.
- **Titles are simple.** They name the event and the first few steps. They do not explain intent.
- **The inside of a Math Expression node is left alone.** Unreal builds it from the formula and builds it anew by itself.
- **Some graphs are refused.** Behavior Trees and state machines, because position or arrangement means something there. PCG and Control Rig, because they store positions in a way of their own.
- **Niagara, Sound Cues and MetaSounds get no lanes.** Their editors draw their own wires, so a long wire can still pass behind a node: 7 of 100 wires in the Niagara scripts of UE 5.9, 13 of 100 before a tidy. In 51 of these 955 graphs the score is lower after a tidy than before, by 20 points at most. Undo or **Put the old layout back** returns to the old one, and the option **Smallest Gain** leaves such graphs alone.
- **The command line only handles Blueprints.** A material or a MetaSound has to be open in its editor.
- **Tidying while you work is only for Blueprints,** and only for the graph that you clicked last. In a graph of a material every change would move everything, because everything is connected.

## Compared with other tools

Taken from the tools' own pages on 28 December 2026. None of them was run for this table. A dash means that the pages read do not say.

| | Unspaghetti | [Blueprint Assist](https://blueprintassist.github.io/) | [Graph Tamer](https://forums.unrealengine.com/t/whitetail-studios-graph-tamer-free-graph-organiser-plugin/2860966) | [Flowsmith](https://forums.unrealengine.com/t/pieria-software-flowsmith-blueprint-formatter-auto-layout/2876087) | [Graph Tidy for Vinnie](https://github.com/professor-vincent/graph-tidy-for-vinnie) | [Graph Formatter](https://github.com/howaajin/graphformatter) |
|---|---|---|---|---|---|---|
| Ready to install | yes, for 5.5 and 5.9 | store page | Fab | Fab | yes, for 5.8 | yes, Win64 |
| Materials | yes | yes | yes | no | yes | – |
| Animation graphs | yes | – | yes | no | yes | – |
| Niagara | scripts | – | yes | no | no | – |
| Sound graphs | Sound Cue, MetaSound | Sound Cue | Sound Cue, MetaSound | – | no | – |
| Formats while you work | as an option, one event at a time | yes | – | on command | on command | – |
| Creates and connects nodes by keyboard | no | yes | – | – | – | – |
| Checks that the logic is unchanged | yes | – | yes | yes | – | – |
| Keeps wires clear of nodes | draws lanes, adds nothing; or reroute nodes | reroute nodes | reroute nodes | few reroute nodes | reroute nodes | – |
| Python | yes | – | yes | no | yes | – |
| Command line | yes | – | yes | – | – | – |
| Source | MIT | – | – | – | MIT | MIT |

## What comes next

1. UE 5.6, 5.7 and 5.8, then the older versions.
2. Fewer crossings for values that many steps read: an option for small copies of plain reads next to each reader.
