# Contributing

## Report a graph that looks bad

1. Open it, then **Unspaghetti menu > Export for a bug report**. The file holds sizes, positions and connections. Names are replaced by numbers.
2. Open an issue, attach the file and say what bothers you. A picture helps (menu > Save a picture), but it shows your names.

## Build

The engine alone, no Unreal needed. This builds it and runs every test that GitHub runs:

```
bash Scripts/check.sh
```

It also runs before every push once you have done `git config core.hooksPath .githooks`.

The plugin, for one Unreal version:

```
RunUAT BuildPlugin -Plugin=C:\path\Unspaghetti.uplugin -Package=C:\out\Unspaghetti -TargetPlatforms=Win64
```

The tests inside the editor. They open Blueprint editors with nodes made for the test, press the shortcuts and run every command of the menu. Use a project of your own with the plugin in its `Plugins` folder; nothing is saved:

```
UnrealEditor C:\path\Project.uproject -ExecCmds="Automation RunTests Unspaghetti; Quit" -unattended
```

The downloads, one zip per Unreal version, from the last commit:

```
powershell -ExecutionPolicy Bypass -File Scripts\Package.ps1 -Engine 5.5,5.9
```

The rule for AI agents, against a stand-in for the editor that is one Python file, so without Unreal:

```
python Tests/AgentRule/check.py
```

To see what a real agent makes of the rule, give it `Agents/unspaghetti.md`, `Tests/AgentRule/fake_editor.py` as its editor and a task, then run `check.py fake_project.json`.

## See what a change does

```
build/Release/unspaghetti_tool Tests/Examples/player.txt
build/Release/unspaghetti_tool Tests/Examples/player.txt again svg=C:/pictures
build/Release/unspaghetti_tool Tests/Examples/door_edit.txt event=0 again
```

The first line prints overlaps, hidden wires, crossings and score before and after. The second also checks that a second tidy moves nothing and draws both states. The third tidies only the event of node 0.

## Pull requests

- One change per pull request. Every change goes through one, `main` is never pushed to directly.
- Layout changes: say what the numbers were before and after on the examples.
- Keep the six rules at the end of [ARCHITECTURE.md](docs/ARCHITECTURE.md).
- Do not add graphs from a private project. Export without names, or invent one like `Tests/Examples/make_example.py`.
- Say which Unreal version you compiled and tried it in. "Not tried in the editor" is a fine answer, silence is not.
