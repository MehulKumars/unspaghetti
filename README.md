<p align="center"><img src="Resources/Icon128.png" width="104" alt="Unspaghetti logo"></p>
<h1 align="center">Unspaghetti</h1>
<p align="center"><b>Turns spaghetti Blueprints into readable ones, without touching the logic.</b><br>An editor plugin for Unreal Engine 5. Free and open source.</p>
<p align="center">
<a href="https://github.com/MehulKumars/unspaghetti/actions/workflows/core.yml"><img src="https://github.com/MehulKumars/unspaghetti/actions/workflows/core.yml/badge.svg" alt="Engine tests"></a>
<img src="https://img.shields.io/badge/Unreal_Engine-5.5_%7C_5.9-313131?logo=unrealengine" alt="Unreal Engine 5.5 and 5.9">
<img src="https://img.shields.io/badge/release-0.1.0_beta_3-3a6ea5" alt="Release 0.1.0 beta 3">
<a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-3c8c5a" alt="MIT license"></a>
</p>
<p align="center"><a href="#install">Install</a> · <a href="#use">Use</a> · <a href="docs/EXAMPLES.md">Examples</a> · <a href="docs/HOW_IT_WORKS.md">How it works</a> · <a href="docs/ARCHITECTURE.md">Architecture</a> · <a href="docs/OPTIONS.md">Options</a> · <a href="docs/LIMITS.md">Tests and limits</a></p>

**Before:** 25 nodes placed in a grid, the way scripts and AI tools do it. 26 of 28 wires run behind nodes.

![A door Blueprint, nodes in a grid, wires everywhere](docs/images/door-before.png)

**After:** one box per event, straight rows, no wire behind a node. Same nodes, same connections.

![The same door Blueprint, tidy](docs/images/door-after.png)

<sub>Pictures from UE 5.9, made with the plugin's own "Save a picture". The door is invented, and you can <a href="docs/EXAMPLES.md#a-door">paste it into your own project</a>. More: <a href="docs/EXAMPLES.md">a player character with 90 nodes, a material, nodes added later</a>.</sub>

**Tested on 594 Blueprints:** 76 from a real game in UE 5.5 and 518 that ship with UE 5.9. After the tidy, every node, value and connection was the same in all of them. [The results](docs/LIMITS.md)

> [!TIP]
> Commit or copy your Blueprints before the first big tidy. Then you, or your AI agent, can compare them with the originals afterwards. [A prompt for your agent](#let-your-ai-agent-do-it)

## What it does

| | |
|---|---|
| **Places nodes** | Execution runs left to right in straight rows. Values stand under the step that reads them. Nothing overlaps. |
| **Draws titled boxes** | One per event ("On start", "Every frame", "Player input"), one per output of a Sequence, a Switch or a Timeline, a red one for nodes that never run. |
| **Knows more than Blueprints** | Materials, animation graphs, Niagara scripts, Sound Cues and MetaSounds are read from their result and laid out in columns. [How](docs/HOW_IT_WORKS.md#graphs-without-an-execution-line) |
| **Leads wires round nodes** | A wire that would run behind a node takes a free lane. Lanes are only drawn: nothing is added to your Blueprint. For colleagues without the plugin the same can be done with [real reroute nodes](docs/HOW_IT_WORKS.md#reroute-points-instead-of-lanes). |
| **Keeps up while you work** | Switch it on, and every new wire tidies the event it belongs to. What is in the way makes room, the rest stays put. [How](docs/HOW_IT_WORKS.md#one-event-at-a-time) |
| **Shows what belongs together** | Select a node: its wires stand out, all others fade. The outline lists every event, one click takes you there. |
| **Respects your work** | Your comment boxes are fitted round their nodes again, text unchanged. Write `[Lock]` in one and its content stays as it is. |
| **Tells you how bad it is** | A [score from 0 to 100](docs/SCORE.md) for one graph, or a table for a whole project. |

## How your logic stays safe

A tidy changes positions and comment boxes, nothing else. Reroute points come only if you ask for them, and Unreal removes them when it compiles. And it checks itself:

```mermaid
flowchart LR
    a["Fingerprint of<br/>every node, pin,<br/>value, connection"] --> b["Move nodes,<br/>renew boxes"] --> c{"Fingerprint<br/>still the same?"}
    c -->|yes| d["Done.<br/>One Ctrl+Z takes it back"]
    c -->|no| e["Undone by itself,<br/>and you are told<br/>what differed"]
```

- The layout from before every tidy is kept, so you can put it back days later.
- `-Deep` on the command line compiles before and after and [compares the two programs](docs/HOW_IT_WORKS.md#the-same-program), step by step.
- Graphs in which a position has a meaning, such as Behavior Trees, are refused.

## Install

**UE 5.5 or 5.9 on Windows, no compiler needed**

1. Download the zip for your engine from [Releases](https://github.com/MehulKumars/unspaghetti/releases).
2. Unpack it into the `Plugins` folder of your project (make one if there is none), so that you get `YourProject/Plugins/Unspaghetti/Unspaghetti.uplugin`.
3. Start Unreal. It works in Blueprint-only and in C++ projects.

**Any other UE 5 version, or your own build**

The downloads are built and tested for 5.5 and 5.9. For another version, build the plugin from source and try it on a copy of a few Blueprints first.

Copy this repository to `YourProject/Plugins/Unspaghetti`. A C++ project builds it when you open it. For a Blueprint-only project build it once, with Visual Studio and its C++ workload installed:

```
"C:\Program Files\Epic Games\UE_5.6\Engine\Build\BatchFiles\RunUAT.bat" BuildPlugin -Plugin="C:\path\to\Unspaghetti.uplugin" -Package="C:\out\Unspaghetti" -TargetPlatforms=Win64
```

It is an editor plugin. Nothing of it ends up in your packaged game.

## Use

Open a Blueprint, a material, a Niagara script, a Sound Cue or a MetaSound and press **Unspaghetti** in the toolbar. The arrow beside it opens the menu.

![The Blueprint editor with the menu of the plugin open](docs/images/editor.png)

| Action | Where |
|---|---|
| Tidy the open graph | **Ctrl+Alt+T** |
| Tidy the selected nodes, leave the rest | **Ctrl+Alt+Shift+T** |
| Wires on lanes, on or off | **Ctrl+Alt+L** |
| Tidy one event, the others only make room | menu, or right-click a node |
| Tidy the whole Blueprint, all graphs | menu |
| Tidy while I work, on or off | menu |
| Check the score, change nothing | menu |
| Outline of all events and sections | menu |
| Put in reroute points for people without the plugin, or take them out | menu |
| Put the old layout back | menu |
| Save a picture of the whole graph | menu |
| Export for a bug report, without names | menu |

Shortcuts can be changed in Editor Preferences > Keyboard Shortcuts. Spacing, boxes, colours, wires and safety: [all options](docs/OPTIONS.md).

### Let your AI agent do it

**Every Blueprint it edits, without being asked.** An agent cannot see how a graph looks, so its nodes end up anywhere. Give it the rule [Agents/unspaghetti.md](Agents/unspaghetti.md): it thinks about the logic only, and calls the plugin when it is done with a Blueprint. The agent needs a tool that runs Python in the open editor, for example from an MCP server for Unreal.

| Agent | Where the rule goes, in the folder of your `.uproject` |
|---|---|
| Claude Code | copy the file to `.claude/rules/unspaghetti.md` |
| Codex, Cursor and others that read `AGENTS.md` | add the text of the file to `AGENTS.md` |

**Blueprints that are messy already.** Close the editor, change the two paths and paste this into Claude Code, Codex, Cursor or any other agent that can run commands:

```
Tidy my Blueprints with the Unspaghetti plugin.
Project: C:/MyProject/MyProject.uproject    Folder: /Game/Blueprints

1. Make a save point first: commit the project, or copy its Content folder to a place outside the project.
2. Run UnrealEditor-Cmd.exe from Engine/Binaries/Win64 of the Unreal version that the project uses:
   UnrealEditor-Cmd.exe <project> -run=Unspaghetti -Path=<folder> -Apply -Deep -Save -unattended -Report=C:/Reports/unspaghetti.csv
   It moves nodes, compares every Blueprint and its compiled program with the state before,
   and saves only those that passed.
3. Read the report and the log. Tell me the score, overlaps and hidden wires before and after,
   and name every Blueprint with the line "is not saved" and the reason.
4. Compare the Content folder with the save point: only the Blueprints that were tidied may have changed.
Do not edit any Blueprint yourself.
```

### From a script or a build server

```python
import unreal
bp = unreal.load_asset("/Game/Blueprints/BP_Door")
for report in unreal.UnspaghettiLibrary.tidy_blueprint(bp):
    print(report.message)
```

```
UnrealEditor-Cmd Project.uproject -run=Unspaghetti -Path=/Game/Blueprints -unattended -Report=C:/Reports/scores.csv
UnrealEditor-Cmd Project.uproject -run=Unspaghetti -Path=/Game/Blueprints -unattended -Apply -Deep -Save
```

The first command only measures. The second tidies, compares the compiled programs and saves what passed. [All switches and functions](docs/OPTIONS.md#command-line)

## How it is built

![Editor on top, the editor module in the middle, the layout engine below](docs/architecture.svg)

The layout engine is plain C++ and knows nothing about Unreal. It gets a copy of the graph and returns positions, so it can be tested in seconds and cannot damage a Blueprint. [Architecture](docs/ARCHITECTURE.md) · [The steps in pictures](docs/HOW_IT_WORKS.md)

## Measured

The engine alone, one thread, laptop with a Ryzen 7 250, 759 graphs of a private project (25,262 nodes, 30,804 wires, estimated node sizes):

| | Before | After |
|---|---|---|
| Overlapping pairs of nodes | 2,242 | **0** |
| Wires hidden behind nodes | 12,876 | **297** |
| Crossings | 116,585 | **28,077** |
| Average score | 68 | **98** |

About 2 seconds for all of them, 0.4 seconds for the largest (1,322 nodes). Laying out one event again, as it happens while you work, takes 0.2 ms on average and 7 ms at most. `unspaghetti_tool` measures any graph you export from the menu.

## What it supports

| | |
|---|---|
| **Engine** | UE 5.5 and 5.9 on Windows, ready to install |
| **Graphs** | Blueprints, materials, animation graphs, Niagara scripts, Sound Cues, MetaSounds |
| **Not yet** | PCG, Control Rig |

All test results, the known limits and a comparison with other tools: [Tests and limits](docs/LIMITS.md)

## Help

A graph that still looks bad is the most useful report there is: [how to send one without giving away your project](CONTRIBUTING.md). Pull requests are welcome.

[MIT](LICENSE) © 2026 MehulKumars. Not affiliated with Epic Games. Unreal Engine is a trademark of Epic Games, Inc.
