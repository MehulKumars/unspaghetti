# Architecture

Two modules. One knows Unreal, the other knows layout. They meet in a single plain data structure. (A third one of thirty lines only [holds a place in a list](#how-lanes-are-drawn).)

![Editor on top, the editor module in the middle, the layout engine below](architecture.svg)

Only one arrow changes your project, the orange one. `WireLanes` gets its copies from `GraphReader` too, and so do the outline and the picture export.

Why it is split like this:

- **The engine can be tested in seconds**, on any computer, without Unreal. Every pull request runs it against random graphs on Windows and Linux.
- **A new Unreal version touches one module only.** The engine does not change when Epic renames a class.
- **The engine cannot damage a Blueprint.** It gets a copy and returns numbers. Only `Tidier` writes to a graph.

## The data between the two

```mermaid
classDiagram
    direction LR
    class Graph {
        nodes
        pins
        wires
    }
    class Node {
        x, y, w, h
        comment, event, entry
        splitter, reroute, locked
        title, gist
    }
    class Pin {
        node
        out, exec, hidden
        y inside the node
    }
    class Wire {
        from pin
        to pin
    }
    class Options {
        gaps, grid, columns
        which boxes
        how wires are led
    }
    class Result {
        position per node
        boxes
        routes
        neverRuns per node
    }
    class Metrics {
        overlaps, hidden
        crossings, backwards
        score
    }
    Graph *-- Node
    Graph *-- Pin
    Graph *-- Wire
    Graph ..> Result : tidy
    Options ..> Result : tidy
    Graph ..> Metrics : measure
```

All of it is in one header: [`Core.h`](../Source/UnspaghettiCore/Public/Unspaghetti/Core.h).

## What happens when you press the button

```mermaid
sequenceDiagram
    actor You
    participant T as Tidier
    participant R as GraphReader
    participant E as Engine
    participant L as LogicCheck
    participant G as Blueprint graph

    You->>T: Tidy
    T->>R: copy the graph
    R->>G: read nodes, pins, wires, widget sizes
    R-->>T: plain copy
    T->>E: tidy(copy, options)
    E-->>T: positions, boxes, lanes
    T->>L: fingerprint of the logic
    T->>T: keep the old layout in Saved/Unspaghetti
    T->>G: move nodes, renew boxes (one undo step)
    T->>L: fingerprint again
    alt same
        T-->>You: score, overlaps, hidden wires: before and after
    else different
        T->>G: undo
        T-->>You: what differed, nothing has changed
    end
```

For a whole Blueprint all graphs share one undo step. If one of them fails the check, all of them are taken back.

## How lanes are drawn

Nothing is written into the graph. The editor asks a plugin whether it wants to draw the wires of a panel, and `WireLanes` says yes for Blueprints, animation graphs and materials. Working out lanes takes longer than one frame may take, so painting never waits for it.

```mermaid
stateDiagram-v2
    direction LR
    [*] --> Drawn
    Drawn --> Waiting : a node moved or a wire changed
    Waiting --> Waiting : still moving
    Waiting --> Measuring : at rest for 0.12 s
    Measuring --> Measuring : at most 6 ms per frame
    Measuring --> Routing : all sizes known
    Routing --> Drawn : worker thread is done
```

In a material or an animation graph the plugin first asks the engine for the object that would have drawn the wires without it. Colours, thickness and arrows still come from there, only wires with a lane are drawn differently.

Unreal keeps a list of those who may draw wires and takes the first one that answers. Its own sound editor, and in UE 5.9 its material editor too, enter themselves before ordinary plugins are loaded. So `UnspaghettiWires` starts earlier than the rest, takes the first place, and passes every question on to `WireLanes`.

While new lanes are being worked out the old ones stay on screen. A wire whose node has moved away from its lane is drawn as the editor's normal curve until the new lane is ready.

## Tidying while you work

Off by default. `KeepTidy` looks at the connections of the graph that was clicked last, five times a second, and reacts to one thing only: a wire that was not there before.

```mermaid
stateDiagram-v2
    direction LR
    [*] --> Watching
    Watching --> Resting : a new wire
    Resting --> Resting : another new wire, a mouse button,<br/>an open menu, typing, Play
    Resting --> Tidying : 0.8 s of rest
    Resting --> Watching : undo
    Tidying --> Watching : only this event, one undo step,<br/>logic checked
```

It uses the same `Tidier` and the same check as the button. No score is worked out and only the boxes that changed are drawn anew, because this has to be over before you notice it.

## Command line

```mermaid
flowchart LR
    list["-Path, -Assets or -List"] --> load["load Blueprint"]
    load --> apply{"-Apply?"}
    apply -->|no| score["score only"] --> report
    apply -->|yes| tidy["tidy in memory"] --> logic{"logic same?"}
    logic -->|no| skip["never saved<br/>exit code 1"] --> report
    logic -->|yes| deep{"-Deep?"}
    deep -->|yes| code{"same program?"}
    code -->|no| skip
    code -->|yes| save
    deep -->|no| save["-Save writes it"]
    save --> report["-Report writes a table"]
```

## Where to find what

| File | What it does |
|---|---|
| **UnspaghettiCore** | |
| `Public/Unspaghetti/Core.h` | the whole interface of the engine |
| `Private/Layout.cpp` | reading order, rows, branches, value nodes |
| `Private/Boxes.cpp` | `tidy()`: columns, titled boxes, your own comment boxes |
| `Private/Event.cpp` | `tidyEvents()`: one event again, the others make room |
| `Private/Flow.cpp` | `tidy()` for graphs without an execution line: materials, animation, Niagara, sound |
| `Private/Lanes.cpp` | `route()`: ways for wires |
| `Private/Points.cpp` | `knots()`: a lane as reroute points, shared between the wires of one pin |
| `Private/Program.cpp` | `comparePrograms()`: two compiled Blueprints, compared by what runs after what |
| `Private/Measure.cpp` | `measure()`: the editor's curve, overlaps, hidden wires, crossings, score |
| `Private/Internal.h` | small helpers shared by those seven |
| **UnspaghettiEditor** | |
| `Public/UnspaghettiLibrary.h` | functions for Python and Blueprints |
| `Public/UnspaghettiSettings.h` | every option with its default |
| `Private/UnspaghettiEditorModule.cpp` | toolbar, menus, shortcuts, notifications |
| `Private/GraphReader.cpp` | Unreal graph to plain copy, node sizes, titles |
| `Private/GraphKinds.cpp` | what differs between Blueprints, materials, Niagara and the rest |
| `Private/Tidier.cpp` | applies a result, undo, old layouts |
| `Private/KeepTidy.cpp` | notices new wires and has their event tidied, if that is switched on |
| `Private/ReroutePoints.cpp` | puts reroute nodes in and takes them out; everything else looks straight through them |
| `Private/CompileOrder.cpp` | finds the place in the list of nodes at which new boxes change nothing for the compiler |
| `Private/LogicCheck.cpp` | fingerprint of the logic, bytecode as text, what functions do |
| `Private/WireLanes.cpp` | lanes in the background, drawing, hovering |
| `Private/SUnspaghettiOutline.cpp` | the outline tab |
| `Private/Picture.cpp` | whole graph into a PNG |
| `Private/UnspaghettiCommandlet.cpp` | command line |
| `Private/EditorTest.cpp` | tests with real editor windows and the real shortcuts |
| **Tests** | |
| `Tests/Tests.cpp` | random graphs, rules that must always hold |
| `Tests/Tool.cpp` | measures and draws graphs from text files |
| `Tests/GraphFile.h` | that text format |
| **Scripts** | |
| `Scripts/Package.ps1` | compiles for each engine version and packs the downloads |

## Rules that every change keeps

1. The engine has no Unreal types, no global state and no randomness. The same graph gives the same result.
2. Only `Tidier` writes to a graph, and always inside an undo step.
3. Painting never waits for the engine.
4. No node of the logic is added or removed, and every wire keeps its two ends. Reroute points only come when a person asked for them.
5. Nothing is saved or compiled unless a person or a command line asked for it.
6. Nothing moves by itself unless "Tidy while I work" is on.
