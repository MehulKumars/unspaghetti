# Where it falls short

Last updated 28 December 2026, version 0.1.0.

## Not proven yet

| | State |
|---|---|
| Layout engine | tested: rules on random graphs for every change, 759 real graphs measured |
| Compiles for UE 5.5.4 and 5.9, Windows | yes, without warnings |
| **Running inside the editor** | **not tested.** Buttons, drawing, undo, the logic check and the command line have only been compiled |
| UE 5.0 to 5.4 and 5.6 to 5.8 | not built |
| Mac and Linux editors | not built; the engine alone is tested on Linux |
| Real node sizes | all numbers below use estimated sizes |
| Materials, animation, Niagara, Sound Cues | the layout is tested on random graphs; **not one real material has been tidied yet** |
| Tidying while you work | the layout is tested by adding nodes to random tidy graphs; how it feels in the editor is **not known** |

Until the third line changes, use it on a copy of a project under version control.

## Weak spots that are known and measured

On 759 graphs of one private project (25,262 nodes, 30,804 wires):

| | Before | After | What is left |
|---|---|---|---|
| Wires hidden behind nodes | 12,876 | 379 | about 1 in 80, nearly all in very dense graphs |
| Crossings | 116,585 | 31,219 | a value that many steps read still crosses a lot |
| Overlapping nodes | 2,242 | 0 | only inside `[Lock]` boxes, which are left alone |

- **A second tidy can move nodes.** In 1 of the 759 graphs, 41 of its 791 nodes: a hand-made box round events of different kinds had to let go of some of them, and only the second tidy knows that.
- **30 of 221 hand-made boxes** no longer hold all of their nodes, because the nodes ended up in different places.
- **Very large graphs take a moment.** 1,322 nodes: about 1 second. A random graph with 1,842 nodes and 2,783 wires: 2.7 seconds, and 595 of its wires stayed hidden.

## By design

- **Lanes need the plugin.** They are drawn, not stored. A colleague without the plugin sees the new positions and boxes, but normal curves. If that matters, put in reroute points.
- **Reroute points are real nodes.** On the 759 graphs it takes 9,531 of them for 5,710 wires. They are only put into Blueprints. Wires of delegates and of pins without a type get none.
- **Reroute points can change an order that rarely matters.** Unreal follows connections in the order in which they were made. When one output feeds two values and both of them change something, for example two "Random Float in Range from Stream" on one stream, they can swap places. The same happens when you double-click a wire by hand. `-Deep` compares the bytecode and shows it.
- **It does not make a graph smaller.** Nothing is moved into functions, no node is copied or removed. A graph that does too much still does too much.
- **Titles are simple.** They name the event and the first few steps. They do not explain intent.
- **Some graphs are refused.** Behavior Trees and state machines, because position or arrangement means something there. MetaSound, PCG and Control Rig, because they store positions in documents of their own.
- **Niagara and Sound Cues get no lanes.** Their editors draw their own wires, so a long wire can still pass behind a node.
- **The command line only handles Blueprints.** A material has to be open in its editor.
- **Tidying while you work is only for Blueprints,** and only for the graph that you clicked last. In a graph of a material every change would move everything, because everything is connected.

## What others have and this does not

Taken from the tools' own pages on 28 December 2026. None of them was run for this table. A dash means that the pages read do not say.

| | Unspaghetti | [Blueprint Assist](https://blueprintassist.github.io/) | [Graph Tamer](https://forums.unrealengine.com/t/whitetail-studios-graph-tamer-free-graph-organiser-plugin/2860966) | [Flowsmith](https://forums.unrealengine.com/t/pieria-software-flowsmith-blueprint-formatter-auto-layout/2876087) | [Graph Tidy for Vinnie](https://github.com/professor-vincent/graph-tidy-for-vinnie) | [Graph Formatter](https://github.com/howaajin/graphformatter) |
|---|---|---|---|---|---|---|
| Ready to install | **no**, compile it | store page | Fab | Fab | yes, for 5.8 | yes, Win64 |
| Materials | yes | yes | yes | no | yes | – |
| Animation graphs | yes | – | yes | no | yes | – |
| Niagara | scripts | – | yes | no | no | – |
| Sound graphs | Sound Cue | Sound Cue | Sound Cue, MetaSound | – | no | – |
| Formats while you work | as an option, one event at a time | yes | – | on command | on command | – |
| Creates and connects nodes by keyboard | **no** | yes | – | – | – | – |
| Checks that the logic is unchanged | yes | – | yes | yes | – | – |
| Keeps wires clear of nodes | draws lanes, adds nothing; or reroute nodes | reroute nodes | reroute nodes | few reroute nodes | reroute nodes | – |
| Python | yes | – | yes | no | yes | – |
| Command line | yes | – | yes | – | – | – |
| Source | MIT | – | – | – | MIT | MIT |

If you need MetaSound or PCG, or want to build nodes by keyboard, one of the others is the better choice today.

## What comes next

1. Run it in the editor: tidy, undo, logic check, bytecode, lanes, old layouts. On copies first, then on a whole project.
2. Real screenshots, and a download that needs no compiler.
3. UE 5.6, 5.7 and 5.8, then the older versions.
4. Fewer crossings for values that many steps read: an option for small copies of plain reads next to each reader.
