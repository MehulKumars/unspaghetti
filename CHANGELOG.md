# Changelog

## Next

- **The inside of Math Expression nodes is left alone.** Unreal builds that graph from the formula and builds it anew by itself, so a layout did not last there, and reroute points left an error mark on the node.
- **Reroute points no longer change the order of input events.** In an event graph with several keys or actions, Unreal could bind them in another order once reroute nodes stood in it. A graph with two or more of them now gets no reroute points, and neither does one with a step that reads two random numbers, because these could swap, and the message says why. The option **Keep Order** switches this off.
- A [rule for AI agents](Agents/unspaghetti.md): Claude Code, Codex, Cursor and others tidy every Blueprint they edit without being asked.

## 0.1.0 beta 3, 28 December 2026

### Fixed since beta 2

Beta 1 and 2 had all of these and are no longer offered. If you have one of them, replace it with beta 3.

- **The editor closed at every start,** because the plugin asked for the Blueprint editor too early.
- **A key without a value lost its step.** Measuring a node wrote the text "None" into empty key pins, and the compiler then left out the step that sets the key. The logic check did not see it, because its first fingerprint was taken after measuring. Now measuring puts everything back, the fingerprint is taken first, and it knows the values that Unreal fills in by itself.
- Undo left nodes behind that a script or an AI tool had made. They were not marked for undo.
- Pictures were empty, and pictures of very big graphs left out nodes.
- Old layouts were not kept for graphs whose name ends with a space, and for graphs deep inside others when the whole path got longer than Windows allows. Now long names are cut, and the message says so when an old layout cannot be saved.

### New since beta 2

- Tested in UE 5.9 on 518 Blueprints that ship with it, one part of them saved and loaded again. See [tests and limits](docs/LIMITS.md).
- A wire that has a large event in its way finds the way round the outside, and a lane that a box title blocks no longer takes the place of one that can be used. In 759 real graphs 297 instead of 379 wires stay hidden, with 10% fewer crossings.
- **Wires on lanes in the materials of UE 5.9.** They were drawn as normal curves behind the nodes, although the message said that none is hidden: the material editor of 5.9 starts before ordinary plugins, and Unreal takes the first one that offers to draw wires. In UE 5.5 it worked.
- **Wires on lanes in animation graphs.** They had been left out while an animation is being watched, and Unreal watches the preview from the moment the editor opens. Now they are drawn, and still show the weight of every pose by their thickness and the dots that run along them.
- Saved pictures look like the editor: before, the colours were too pale, new icons were white squares, and the zoom level was written in the corner.
- Titles of boxes write functions the way the nodes do: "Set Scalar Parameter Value", not "SetScalarParameterValue".
- The outline counts the nodes of a graph without its boxes, as the message after a tidy does.
- [Examples](docs/EXAMPLES.md) with pictures from the editor: a door, nodes added later, a player character with 90 nodes, a material.
- The toolbar button no longer shows a neat graph that keeps its layout as a failure.
- `-Report` names every Blueprint with its folder, because two can have the same name. Names of graphs are in quotes, because a function can have a comma in its name.
- A check after a tidy shows the same score as the tidy. Before, it measured the graph without the lanes that are drawn in it.
- Niagara scripts, Sound Cues and MetaSounds, whose wires Unreal draws: long wires are kept level and get more room, and of four layouts the one with the best score is taken. In the 955 graphs of the Niagara scripts of UE 5.9, 4,687 of 64,636 wires pass behind a node instead of 8,090 (8,611 before a tidy).
- Tests inside the editor: shortcuts, toolbar and every command of the menu, and a tidy, undo, redo and the way back for real materials, sounds, Niagara modules and a MetaSound.
- Long comments round small nodes stay readable: their box gets wider or higher. Before, a node covered the second line of the text.
- New boxes are put where the compiler does not notice them. In 9 of 230 Blueprints of Epic's templates they had changed the order in which input events are bound.
- A graph in which a new box could still make two random numbers or two input events change places gets no new boxes.
- `-Deep` follows the program instead of comparing text, so a Blueprint in which only blocks have moved is no longer refused. In Python: `compare_program`.
- `-Deep` also compares the order in which input events are bound, and says so when a Blueprint does not compile. Blueprints without any nodes no longer count as a problem.
- `-Deep` no longer mixes up equal calculations that stand side by side. It had called 6 of 288 Blueprints that ship with UE 5.9 different although they were not.
- `-Deep` looks up a virtual function in the class of its object. Before, a function of the same name in any other class could make it an action, and the check stricter than it has to be.
- An option and `-Gain=` on the command line: a graph that is neat already keeps its layout.

### What it can do

- Layout engine: rows, value nodes, titled boxes, columns, lanes for wires, score.
- Editor plugin: tidy a graph, a selection, one event or a whole Blueprint; check; outline; lanes drawn without reroute nodes; follow the selection; old layouts can be put back.
- Logic check around every tidy.
- Outputs of a Timeline and of nodes that report back later, such as Play Montage, get titled boxes like those of a Sequence.
- An output of a list can no longer reach back under the node it belongs to.
- Materials, animation graphs, Niagara scripts, Sound Cues and MetaSounds: a layout of their own, read from the result.
- Lanes as real reroute nodes, as an option, for people who open the Blueprint without the plugin.
- Tidy one event: it keeps its place, the others only make room.
- Tidy while you work, as an option: every new wire tidies the event it belongs to.
- Boxes and nodes that are in their place already are not touched, so a file changes less.
- Selecting a node also highlights its wires behind reroute nodes.
- Save a picture of a whole graph.
- Python functions and a command line.
- Ready-made downloads for UE 5.5 and 5.9 on Windows.
- Export a graph for a bug report, without the names of your project.
- Documentation: how it works, architecture, options, limits compared with other tools, contributing.
