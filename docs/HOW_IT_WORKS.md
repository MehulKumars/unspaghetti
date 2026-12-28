# How it works

The whole way from a tangle to a readable graph, on a small invented door Blueprint with 24 nodes. All pictures on this page are drawn by `unspaghetti_tool` in this repository, because it can stop after every step. What it looks like in Unreal: [EXAMPLES.md](EXAMPLES.md).

```mermaid
flowchart LR
    a["1 Read"] --> b["2 Order"] --> c["3 Place"] --> d["4 Box"] --> e["5 Lead wires"] --> f["6 Check"]
```

## 1. Read

![The door Blueprint in a plain grid](steps/0-before.svg)

The graph is copied into plain data: nodes with their size, pins with their height, wires. In the editor the sizes come from the real node widgets, so a node with a long title or an open pin list gets the room it needs. On the command line there are no widgets and sizes are estimated.

## 2. Order

- **Where does it start?** Events, function entries and macro inputs. Each start becomes a block.
- **What runs?** From every start the execution wires are followed. Steps that no start reaches never run and end up in the red box.
- **Who comes first?** Start events, then Tick, overlap and damage, other events, input, bound events, custom events. Within one kind the present order is kept, so a tidy graph does not get shuffled.
- **Who owns a value?** A node without execution pins belongs to the step that uses it first. Other readers get a wire.

## 3. Place

![Only placed: rows from left to right](steps/1-placed.svg)

- The first output of a step continues on the **same row**, pin to pin, so the white line is straight.
- Other outputs start a new row **below**, as close as they fit without touching anything.
- Outputs of a Sequence, a Switch or an input event are stacked **like a list**. So are those of a Timeline ("Update", "Finished") and of nodes that report back later ("On Completed", "On Interrupted"), as soon as two of them are in use.
- Values stand to the left of their reader, **below the white line**.
- Rows longer than 6,400 units continue on the next line, but only at a place where no wire would be torn.
- Everything lands on the 16-unit grid of the editor.

## 4. Box

![With titled boxes](steps/2-boxes.svg)

- Every event gets a box with a title in plain words. A custom event also says who calls it.
- Large outputs of such a list get a smaller box inside, titled with the first few things they do.
- The blocks are filled into columns, as many as give the best shape for a screen. The first event stays where it was, so your view does not jump.
- **Your own comment boxes** are fitted round the same nodes again, smallest first, text unchanged. A text that is longer than its nodes are wide gets a wider box when there is room on the right, otherwise a higher one with more lines. If no clean rectangle exists that holds all of them, the box takes as many neighbouring steps as it can. If there is no room at all, it moves to a row of notes above the graph.
- A box with `[Lock]` in its text moves as one piece with everything inside.

## 5. Lead wires

![Wires on lanes](steps/3-lanes.svg)

Most wires are fine now and keep the editor's own curve. A wire takes a lane when it would pass behind a node, when it runs backwards, or when it is long and steep.

![How a wire finds its way](lane.svg)

1. Lanes near both pins are collected: free level stretches between the rows.
2. Pairs of lanes are joined by an upright corridor. Each way has a price: its length, 30 for every pair of turns, 25 for every wire it crosses.
3. The cheapest ways are tried first. A way that touches another lane slides sideways in steps of 14 units, then 7, then 3.5.
4. Wires of one output pin share a lane, because they carry the same value. Using a lane the pin already has costs less than half.
5. If nothing fits and the wire would stay hidden, a wider search may use any number of corridors.
6. If that fails too, every corridor of the graph is tried, also the ones outside. That is the way round a large event that stands in between.

Lanes keep 8 units away from nodes and do not run over box titles.

### Reroute points instead of lanes

Lanes are drawn by the plugin. Someone without it sees normal curves. For them the same ways can be built from real reroute nodes, with the menu or as an option.

![The larger example below with 41 reroute points](steps/points.svg)

Every point is one more node, so there should be few:

1. Only a wire that would hide behind a node gets any.
2. Every point without which the wire is still in plain sight is left out.
3. Wires of one output pin share their points, and a wire may branch off a point that is already there.

Here that makes 41 points for 26 wires. Every tidy takes the old points out and puts new ones in; reroute nodes that you placed yourself are left alone. The points carry the type of their connection, so no other node is told to rebuild itself. Unreal removes reroute nodes when it compiles.

## 6. Check

The logic cannot change by design: only positions, comment boxes and, if you want them, reroute points are written. The check confirms it on your own graph, every time.

| Compared before and after | |
|---|---|
| Nodes | class, name, order, and every stored property except position and size |
| Pins | id, name, direction, type, value, hidden or shown |
| Connections | every wire, in its order. With reroute points: every wire from its first to its last pin, straight through the points |

If anything differs, the tidy is undone and the message names the node.

**Why positions do not matter to a Blueprint:** the compiler follows wires. In a few other graph types, such as Behavior Trees, children run in the order of their position. Those graphs are refused.

### The same program?

With `-Deep` on the command line, or `get_program` and `compare_program` in Python, the Blueprint is also compiled before and after. Comparing the bytecode as text would be too strict: [a new comment box alone](LIMITS.md#by-design) can make the compiler put a block in another place. So the two programs are followed step by step, from every event and over every jump:

1. Steps and temporary values get their number when they are met, so it does not matter where a block lies.
2. Neighbouring calculations that do not need each other may change places. Everything else keeps its order: actions, values that are stored, random numbers, and functions that are called pure but change something. To know which calculation is which when several look the same, each one is told apart by where its values come from and what they are used for.
3. Input events have to be bound in the same order. That order decides which one is handled first when several events answer the same key, for example "any key" and the key itself, when several Enhanced Input actions come in the same frame, and for axes. Two different keys are always handled in the order in which they were pressed.

| Answer | Meaning |
|---|---|
| identical | byte for byte, apart from numbers that change with every compile |
| the same steps in the same order | only the blocks lie elsewhere |
| the same steps, calculations in another order | only calculations that do not need each other |
| DIFFERENT in ... | the first step that is not the same, before and after |
| NOT COMPARED | the Blueprint does not compile, before or after |

To test the check itself, faults are planted in random programs with every change of this repository: other values, jumps, sources and events, swapped actions, swapped random numbers. All of them have to be found.

## One event at a time

"Tidy this event" and "Tidy while I work" touch as little as possible. Here six nodes were just added to a tidy graph, two of them landed on the box below:

![Six new nodes, dropped where there was room](steps/edit-before.svg)
![The same graph after its first event was tidied](steps/edit-after.svg)

1. The event is laid out by itself, with the same rules as above. Its first node does not move.
2. Whatever is now in its way makes room **as a whole**: an event together with its boxes, a box together with its content. It goes down alone, or to the right with everything that stands there, whichever is shorter.
3. What had to move may push others, but never back, so it always comes to an end.
4. What is in nobody's way keeps its place, also nodes that no event reaches.

A hand-made box round nodes of several events follows its nodes and keeps its margins. In a graph that has never been tidied, tidy the whole graph once first: events that are mixed up with each other have a long way to go.

## Graphs without an execution line

Materials, animation graphs, Niagara scripts, Sound Cues and MetaSounds have no white line that says what comes first. They are read from the other end: from the result.

![A messy material](steps/material-before.svg)
![The same material, tidy](steps/material-after.svg)

46 nodes, 55 wires. Hidden wires 44 before, 0 after. Crossings 122 before, 13 after.

1. **Columns.** The result stands on the right. Every node gets the column just left of its nearest reader.
2. **Free strips.** A wire that passes several columns gets a strip of its own between the nodes, before the nodes are placed.
3. **Order.** Within a column nodes change places until as few wires as possible cross.
4. **Heights.** Every node moves to the height at which most of its wires are level.
5. **Your comment boxes are laid out first, each as one piece,** and then placed like a big node. So a box always keeps every node it held. A node inside two boxes belongs to the smaller one.
6. **What leads to no result** goes to the end, and the message says how many nodes that are.

Where the editor draws the wires itself, a wire does not follow its free strip. There the ends of long wires are pulled level more firmly, and four layouts from close to roomy are tried. The one with the best score is taken.

| | Positions | Wires on lanes | New boxes |
|---|---|---|---|
| Blueprint | yes | yes | yes |
| Animation graph | yes | yes, and they still show the weight of every pose | only for unused nodes |
| Material, material function | yes | yes | no |
| Niagara script | yes | no, its editor draws its own wires | no |
| Sound Cue | yes | no, the same | no |
| MetaSound | yes, while its editor is open | no, the same | no |

In a material the logic check also compares the values and connections of every material expression, because that is where Unreal really keeps them.

A MetaSound keeps everything in a document of its own, positions too. Unspaghetti does not write into it. It moves every node with the same call that runs when you drag one with the mouse, so the MetaSound editor stores the position itself, and undo works as it does for a drag. The logic check compares the whole document before and after, without the parts that only say how the graph looks. A preset has no graph of its own and is left alone.

## A larger example

91 nodes, 114 wires, a Tick with three jobs. Hidden wires 98 before, 0 after. Crossings 1,822 before, 41 after.

![Before](before.svg)
![After](after.svg)

How the score is counted: [SCORE.md](SCORE.md). How the code is built: [ARCHITECTURE.md](ARCHITECTURE.md).
