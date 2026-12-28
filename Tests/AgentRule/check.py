"""Checks Agents/unspaghetti.md, the rule for AI agents. Runs with every pull request, needs nothing but Python.

1. Every function and every field of the report that the rule names exists in UnspaghettiLibrary.h.
2. Its code runs in the stand-in for the editor and tidies what it should, and nothing else.
3. `python check.py fake_project.json` looks at what an agent really did there: was everything that changed tidied, after the last change and before saving?
"""
import contextlib, io, json, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import fake_editor as fake

RULE = os.path.join(HERE, "..", "..", "Agents", "unspaghetti.md")
EDITS = ("add_node", "connect", "disconnect", "remove_node")


def judge(data):
    """What an agent did wrong, one sentence each."""
    wrong, log = [], data["log"]
    for path in data["blueprints"]:
        mine = [(i, e) for i, e in enumerate(log) if e.get("blueprint") == path]
        edits, tidies = [(i, e) for i, e in mine if e["what"] in EDITS], [(i, e) for i, e in mine if e["what"].startswith("tidy_")]
        saves, name = [i for i, e in mine if e["what"] == "save"], path.split("/")[-1]
        if not edits:
            if tidies: wrong.append("%s was tidied although nothing in it had changed" % name)
            continue
        last = [(i, e) for i, e in tidies if i > edits[-1][0]]
        if not last: wrong.append("%s was changed and not tidied afterwards" % name); continue
        if saves and saves[-1] < last[-1][0]: wrong.append("%s was tidied after it had been saved" % name)
        if len(tidies) > 2: wrong.append("%s was tidied %d times" % (name, len(tidies)))
        if not data["blueprints"][path]["old"]: continue
        if any(e["what"] == "tidy_blueprint" for _, e in tidies): wrong.append("%s was there before and was tidied as a whole" % name)
        new = {e["node"] for _, e in edits if e["what"] == "add_node"} & {n for g in data["blueprints"][path]["graphs"].values() for n in g["nodes"]}
        missing = new - {n for _, e in last if e["what"] == "tidy_events" for n in e["nodes"]}
        if missing: wrong.append("%s: new nodes were not named: %s" % (name, ", ".join(sorted(missing))))
    return wrong


def main():
    rule = open(RULE, encoding="utf-8").read()
    functions, fields = fake.library()
    assert len(functions) >= 14 and {"tidied", "logic_same", "message"} <= fields, "the header could not be read"

    for name in re.findall(r"`([a-z]+_[a-z_]+)`", rule): assert name in functions or name in fields, "%s is not in UnspaghettiLibrary.h" % name
    for name in re.findall(r"(?:UnspaghettiLibrary|tidy)\.(\w+)", rule): assert name in functions, "%s is not in UnspaghettiLibrary.h" % name
    for name in re.findall(r"report\.(\w+)", rule): assert name in fields, "%s is not in the report" % name
    assert len(rule.encode()) < 8000, "the rule is read with every task, keep it short"

    changed, created = re.findall(r"```python\n(.*?)```", rule, re.S)
    project, door = fake.Project.new(), "/Game/Blueprints/BP_Door"
    for kind, title in (("CallFunction", "PlaySound"), ("CallFunction", "PrintString")): project.add_node(door, "EventGraph", kind, title)
    out = io.StringIO()
    with contextlib.redirect_stdout(out): fake.execute_python(project, changed)
    done = project.data["log"][-1]
    assert done["what"] == "tidy_events" and done["nodes"] == ["K2Node_CallFunction_3", "K2Node_IfThenElse_0"], done
    assert "logic same: True" in out.getvalue() and "not found: []" in out.getvalue(), out.getvalue()
    out = io.StringIO()
    with contextlib.redirect_stdout(out): fake.execute_python(project, changed.replace("K2Node_IfThenElse_0", "K2Node_Gone_7"))
    assert "not found: ['K2Node_Gone_7']" in out.getvalue() and project.data["log"][-1]["nodes"] == ["K2Node_CallFunction_3"], out.getvalue()
    try: fake.execute_python(project, changed.replace('"EventGraph"', '"EventGraf"'))
    except KeyError: pass
    else: raise AssertionError("a graph that does not exist has to be noticed")
    with contextlib.redirect_stdout(io.StringIO()): fake.execute_python(project, created)
    assert project.data["log"][-1]["what"] == "tidy_blueprint"

    # The judge itself: it has to see the mistakes that it is there for.
    def told(*steps):
        p = fake.Project.new()
        new = [p.add_node(door, "EventGraph", "CallFunction", "PlaySound") for s in steps if s == "add"]
        p.data["log"] = []
        for s in steps:
            if s == "add": p.log("add_node", blueprint=door, graph="EventGraph", node=new[0])
            elif s == "events": p.log("tidy_events", blueprint=door, graph="EventGraph", nodes=new)
            elif s == "none": p.log("tidy_events", blueprint=door, graph="EventGraph", nodes=["K2Node_Event_0"])
            else: p.log({"whole": "tidy_blueprint"}.get(s, s), blueprint=door)
        return judge(p.data)
    assert told("add", "compile", "events", "save") == [] and told() == []
    for steps in (("add", "save"), ("events", "add", "save"), ("add", "save", "events"), ("add", "whole", "save"), ("add", "none", "save"), ("events",), ("add", "events", "events", "events", "save")): assert told(*steps), steps
    print("the rule for agents is fine: %d functions, %d fields, %d bytes" % (len(functions), len(fields), len(rule.encode())))


if __name__ == "__main__":
    if len(sys.argv) > 1:
        faults = judge(json.load(open(sys.argv[1], encoding="utf-8")))
        print("\n".join(faults) or "everything that changed was tidied"); sys.exit(bool(faults))
    main()
