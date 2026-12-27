# Changelog

## 0.1.0 (not released)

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
