# Options

Editor Preferences > Plugins > Unspaghetti. They are stored for you, not in the project, so nobody else is affected.

## Spacing

| Option | Default | What it does |
|---|---|---|
| Gap Between Steps | 76 | free space between one step and the next |
| Gap Between Branches | 56 | free space between a branch and what stands above it |
| Longest Row | 6400 | a longer row continues on the next line; 0 = never |
| Columns | 0 | columns of events; 0 = as many as fit a screen best |
| Grid | 16 | every node lands on this grid; 1 = no grid |

## Boxes

| Option | Default | What it does |
|---|---|---|
| Event Boxes | on | a titled box round every event |
| Step Boxes | on | a box round every output of a Sequence, a Switch, a Timeline, an input event, or a node that reports back later such as Play Montage |
| Step Box Depth | 2 | how deep step boxes may be nested |
| Smallest Step Box | 4 | outputs with fewer nodes get no box |
| Never Runs Box | on | one red box for everything no event reaches |
| Keep My Comments | on | your boxes are fitted round their nodes again; off = they stay where they are |
| Lock Word | `[Lock]` | a comment with this word keeps everything inside as it is |
| Colours | seven | start, every frame, input, event, custom event, never runs, step |

## Wires

| Option | Default | What it does |
|---|---|---|
| Lanes | Straight | Off = the editor's curves; Curved = curves that bend round nodes; Straight = level and upright lines with round corners; Reroute points = real reroute nodes, put in by every tidy |
| Every Wire Straight | off | straight lanes for all wires, not only for those that need one |
| Lanes In Other Graphs | on | lanes in materials and animation graphs too |
| Lane Gap | 14 | distance between two lanes |
| Corner Radius | 8 | |
| Follow Selection | on | the wires of the selected node stand out, the others fade |
| Faded Wires | 0.22 | how visible the others stay |

**Reroute points** are the only choice that adds nodes to a Blueprint. You can also put them into a single graph from the menu and keep drawn lanes everywhere else. A graph that has them gets new ones with every tidy, until you take them out from the menu. A point that you copy or write a comment on is yours from then on and is treated like any other node.

## While you work

| Option | Default | What it does |
|---|---|---|
| Tidy While I Work | off | after every new wire, the event it belongs to is tidied and what is in the way makes room; Blueprints only |
| Rest Before Tidy | 0.8 | seconds without a new wire before that happens |
| Largest Event While I Work | 300 | events with more nodes are left alone |

It waits as long as a mouse button is down, a menu is open or you are typing in a field. Every one of these tidies is an undo step of its own, so the first Ctrl+Z takes back the tidy and the second one your wire. Undo, moved nodes and removed wires never start a tidy. If a graph takes longer than 0.4 seconds three times, it is left alone until the option is switched off and on again, and you are told.

## Safety

| Option | Default | What it does |
|---|---|---|
| Smallest Gain | 0 | a whole graph keeps its layout when a tidy would raise its score by fewer points than this, unless nodes lie on top of each other; 0 = always tidy. 3 is a good value for a whole project |
| Check Logic | on | compare before and after, undo if anything differs |
| Keep Order | on | no new boxes in a graph in which they would make [input events or two random numbers change places](LIMITS.md#by-design), and no reroute points where they could do that |
| Keep Old Layouts | on | keep the layout from before every tidy in `Saved/Unspaghetti` |
| Old Layouts Per Graph | 20 | the oldest ones are removed |

## Command line

`UnrealEditor-Cmd Project.uproject -run=Unspaghetti -unattended` and the switches below.

`-unattended` is a switch of Unreal itself. Without it, UE 5.9 also starts Live Coding for a command and can then hang when it is done.

| Switch | What it does |
|---|---|
| `-Path=/Game/Folder` | every Blueprint in a folder and below; default `/Game` |
| `-Assets=/Game/A,/Game/B` | only these |
| `-List=C:/Reports/names.txt` | only those in the file, one per line |
| `-Apply` | tidy in memory; without it nothing is changed |
| `-Gain=3` | the option Smallest Gain for this run: neat graphs stay as they are, and a Blueprint without a tidied graph is not saved |
| `-Deep` | with `-Apply`: compile before and after and [compare the programs](HOW_IT_WORKS.md#the-same-program) |
| `-Save` | with `-Apply`: save the Blueprints that passed. With `-Deep`, a Blueprint that did not compile before the tidy cannot be compared, so it is not saved |
| `-Report=C:/Reports/out.csv` | one line per graph: size, score, overlaps, hidden wires, logic, and what was done |

The exit code is 1 when a check failed, or when Unreal itself reported an error, for example a Blueprint that does not compile.

## Python and editor Blueprints

`unreal.UnspaghettiLibrary`

| Function | What it does |
|---|---|
| `tidy_blueprint(blueprint)` | all graphs, one undo step, one report per graph |
| `tidy_graph(graph)` | one graph of any supported kind |
| `tidy_nodes(graph, nodes)` | only these nodes |
| `tidy_events(graph, nodes)` | the events these nodes belong to; they keep their place and what is in the way makes room |
| `check_graph(graph)` | what a tidy would do, without doing it |
| `add_reroute_points(graph)` | leads hidden wires round nodes with real reroute nodes; no other node moves |
| `remove_reroute_points(graph)` | takes out those, and no others |
| `restore_layout(graph)` | the layout from before the last tidy |
| `get_graphs(blueprint)` | the graphs that can be tidied |
| `get_open_graph()` | the graph that was clicked last, in any editor: the only way to reach the graph of an open material or Niagara script |
| `get_program(blueprint)` | compiles and returns the bytecode as text |
| `compare_program(blueprint, before)` | compiles, compares with an earlier text of `get_program` and says in what way it is the same; a text that starts with `DIFFERENT` says where it is not |
| `save_picture(graph, file, scale)` | the whole graph as PNG or JPG |
| `export_graph(graph, file, with_names)` | sizes, positions and connections as text, for a bug report |
