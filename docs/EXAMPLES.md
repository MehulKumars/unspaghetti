# Examples

Four graphs, before and after. They are invented for this page, but built from real nodes, and the Blueprints compile without an error before and after.

The pictures come out of Unreal Engine 5.9. The graphs were saved with the plugin's own **Save a picture**, the last two show the editor window. Click one to see it in full size. All numbers are the ones the plugin reports for exactly these graphs.

| | Nodes | Score | Pairs of nodes on top of each other | Wires hidden behind nodes | Crossings |
|---|---|---|---|---|---|
| [A door](#a-door) | 25 | 42 → 98 | 0 → 0 | 26 → 0 of 28 | 122 → 4 |
| [Six more nodes](#six-more-nodes) | 31 | 38 → 98 | 8 → 0 | 14 → 0 of 34 | 8 → 4 |
| [A player character](#a-player-character) | 90 | 10 → 97 | 18 → 0 | 105 → 0 of 108 | 1,448 → 32 |
| [A material](#a-material) | 44 | 18 → 98 | 6 → 0 | 45 → 0 of 53 | 115 → 10 |

The logic check found the same nodes, pins, values and connections every time.

## A door

**The case:** a script or an AI tool has made a Blueprint that works. Its nodes stand in a grid, in an order nobody can follow.

![25 nodes in a grid, wires run in all directions](images/door-before.png)

**Tidy the open graph** (Ctrl+Alt+T):

![The same nodes in three titled boxes](images/door-after.png)

- Two things start something here, so there are two boxes: the start of the game and the E key.
- What the timeline does on every update has a box of its own inside.
- The Print String at the bottom is connected to nothing. It was easy to miss before. Now it stands in a red box.
- `Get Actor Location` is read by three sounds. Its yellow wires go round the nodes instead of behind them.

You can try this one: open [Door.txt](../Examples/Door.txt), copy all of it, click into the event graph of an empty Actor Blueprint and press Ctrl+V. The nodes appear in their grid. The Blueprint does not have the variables yet, so the compiler will complain until you add them. The tidy works without them.

## Six more nodes

**The case:** the door was tidy. Then somebody added six nodes, and dropped them where there seemed to be room.

![New nodes lie on top of the old ones](images/steps-before.png)

**Tidy this event**, or **Tidy while I work**, which does the same after every new wire:

![The new nodes have found their place in the row](images/steps-after.png)

Only the event with the new nodes was laid out again. Everything else keeps its place, or makes room if it is in the way.

## A player character

**The case:** one event graph that does everything: sprinting with stamina, a flashlight with a battery, looking at things, damage, dying.

![90 nodes in a grid](images/player-before.png)

![One box per event, three boxes inside the Tick](images/player-after.png)

- The Tick runs three jobs from a Sequence. Each has a box of its own, named after its first steps.
- Not everything becomes easy. The camera manager and the movement component are read by several events, so their blue wires run right across the picture. 32 crossings are left.
- Two old nodes are connected to no event. They were lost in the grid, now they stand in the red box.

## A material

**The case:** a material with three hand-made comment boxes and some loose nodes.

![Boxes far apart, long wires between them](images/material-before.png)

![Columns from left to right, the result on the right](images/material-after.png)

- A material has no white line that says what comes first. It is read from the result, backwards.
- Your comment boxes keep their text and every node that was in them.
- Three nodes lead to no result. They stand apart at the top right, and the message after the tidy says how many there are.

## In the editor

The button sits in the toolbar of the Blueprint editor. The arrow beside it opens the menu.

![The Blueprint editor with the menu open](images/editor.png)

**Outline** lists every event and section. One click takes you there.

![The outline of the door](images/outline.png)

More about how it decides: [HOW_IT_WORKS.md](HOW_IT_WORKS.md). What it cannot do: [LIMITS.md](LIMITS.md).
