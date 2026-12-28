# Tidy every Blueprint you edit

This Unreal project has the plugin Unspaghetti. It places nodes, draws a titled box round every event and leads wires round nodes. It never changes nodes, values or connections, and it checks that itself.

You cannot see how a graph looks, so leave the layout to the plugin and think only about the logic.

## What to do

Whenever you add, remove or connect nodes in a Blueprint, tidy it before you save it and before you say that you are done. Do it without being asked.

1. **Finish the logic first.** Leave positions out, or use the default of your tool. Draw no comment boxes round events and add no reroute nodes, the plugin does both. Connect every node or remove it: a node that no event leads to is not placed.
2. **One position does matter:** the first node of a new event. Put it below everything else in the graph, because the event grows from there.
3. **Compile** and fix errors.
4. **Tidy once per Blueprint,** not after every node. Run the Python below in the open editor, with the tool that executes Python there.
5. **Read the report,** then save as you always do. The plugin neither compiles nor saves.

| What you did | What to call |
|---|---|
| changed a Blueprint that was there before | `tidy_events` with the nodes you added or changed. Only their events are laid out again, others at most make room |
| created the whole Blueprint in this task | `tidy_blueprint` |
| the user asks for a tidy of a whole Blueprint | `tidy_blueprint` |

## A Blueprint that was there before

Use the object names of the nodes, such as `K2Node_CallFunction_3`. If your tool returns only an id, ask it for the details of the node. After removing nodes, name the ones that were next to them.

```python
import unreal

BLUEPRINT = "/Game/Blueprints/BP_Door"
CHANGED = {"EventGraph": ["K2Node_CallFunction_3", "K2Node_IfThenElse_0"]}

tidy = unreal.UnspaghettiLibrary
for graph in tidy.get_graphs(unreal.load_asset(BLUEPRINT)):
    names = CHANGED.get(str(graph.get_name()), [])
    nodes = [node for node in (unreal.find_object(graph, name) for name in names) if node]
    if len(nodes) < len(names):
        print("NOT FOUND in", graph.get_name(), len(names) - len(nodes))
    if nodes:
        report = tidy.tidy_events(graph, nodes)
        print("tidied:", report.tidied, "| logic same:", report.logic_same, "|", report.message)
```

## A Blueprint that you created

```python
import unreal

BLUEPRINT = "/Game/Blueprints/BP_Door"

for report in unreal.UnspaghettiLibrary.tidy_blueprint(unreal.load_asset(BLUEPRINT)):
    print("tidied:", report.tidied, "| logic same:", report.logic_same, "|", report.message)
```

## What the report says

- `tidied` is true: done.
- `tidied` is false: nothing was moved, `message` says why. Go on with your task.
- `logic_same` is false: the plugin found a difference and took its tidy back. Do not try again, tell the user the message. If it says that taking it back failed, do not save this Blueprint.

## What not to do

- Do not tidy Blueprints that you have not edited, and no whole Blueprint that was there before, unless the user asks.
- Do not tidy while the game is playing in the editor.
- Do not change nodes or wires to make a graph look better.
- Do not remove comment boxes. What stands in a box with `[Lock]` in its text stays where it is.
- Do not take screenshots to check the layout. The report has the numbers.

If `unreal` has no `UnspaghettiLibrary`, the plugin is missing or switched off. Tell the user once and finish your task without it.

To take a tidy back: one undo in the editor, or `unreal.UnspaghettiLibrary.restore_layout(graph)`.
