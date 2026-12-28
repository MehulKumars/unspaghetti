"""A stand-in for the Unreal editor, so that the rule for AI agents can be tried without Unreal.

It knows Blueprints as nodes and wires in a JSON file, a few editing commands like those of an MCP server, and a Python
module `unreal` with the functions of this plugin. Names and numbers of parameters come from UnspaghettiLibrary.h, so a
call that the plugin does not have fails here too. It does not lay anything out: it only writes down what was called.

    python fake_editor.py new                                   a project with one Blueprint, BP_Door
    python fake_editor.py show /Game/Blueprints/BP_Door
    python fake_editor.py create /Game/Blueprints/BP_Lamp
    python fake_editor.py add_node <blueprint> <graph> <type> <title> [x y]        types: Event CustomEvent CallFunction IfThenElse VariableGet VariableSet
    python fake_editor.py connect <blueprint> <graph> <node> <pin> <node> <pin>
    python fake_editor.py disconnect <blueprint> <graph> <node> <node>
    python fake_editor.py remove_node <blueprint> <graph> <node>
    python fake_editor.py compile <blueprint>
    python fake_editor.py execute_python <file.py>              runs in the "editor", with the module unreal
    python fake_editor.py save <blueprint>

There are no values of pins and no variables: write them into the title. In Git Bash on Windows set MSYS_NO_PATHCONV=1, or it changes /Game/...
"""
import json, os, re, sys, types

HERE = os.path.dirname(os.path.abspath(__file__))
HEADER = os.path.join(HERE, "..", "..", "Source", "UnspaghettiEditor", "Public", "UnspaghettiLibrary.h")
STATE = os.environ.get("FAKE_EDITOR_STATE", "fake_project.json")


def snake(name):
    """TidyBlueprint -> tidy_blueprint, bLogicSame -> logic_same, as Unreal does it for Python."""
    name = re.sub(r"^b(?=[A-Z])", "", name)
    return re.sub(r"(?<=[a-z0-9])(?=[A-Z])", "_", name).lower()


def library():
    """{function: (fewest, most parameters)} and the fields of the report, read from the header."""
    text = open(HEADER, encoding="utf-8").read()
    functions = {}
    for name, inside in re.findall(r"UFUNCTION\([^)]*\) static [\w<>*:& ]+?[ *](\w+)\(([^)]*)\);", text):
        depth, parts = 0, [""]
        for c in inside:
            depth += (c == "<") - (c == ">")
            if c == "," and not depth: parts.append("")
            else: parts[-1] += c
        parts = [p for p in parts if p.strip()]
        functions[snake(name)] = (sum("=" not in p for p in parts), len(parts))
    fields = {snake(n) for n in re.findall(r"UPROPERTY\([^)]*\) \w+ (\w+)", text)}
    return functions, fields


class Project:
    def __init__(self, data): self.data = data

    @staticmethod
    def new():
        p = Project({"blueprints": {}, "log": []})
        door = "/Game/Blueprints/BP_Door"
        p.create(door)
        for graph, kind, title in (("EventGraph", "Event", "BeginPlay"), ("EventGraph", "CallFunction", "EnableInput"), ("EventGraph", "Event", "ActorBeginOverlap"),
                                   ("EventGraph", "IfThenElse", "Branch"), ("EventGraph", "CallFunction", "OpenDoor"), ("EventGraph", "VariableGet", "IsLocked")):
            p.add_node(door, graph, kind, title)
        for a, b in (("K2Node_Event_0", "K2Node_CallFunction_0"), ("K2Node_Event_1", "K2Node_IfThenElse_0")): p.connect(door, "EventGraph", a, "then", b, "execute")
        p.connect(door, "EventGraph", "K2Node_IfThenElse_0", "else", "K2Node_CallFunction_1", "execute")
        p.connect(door, "EventGraph", "K2Node_VariableGet_0", "IsLocked", "K2Node_IfThenElse_0", "Condition")
        p.data["blueprints"][door]["old"] = True
        p.data["log"] = []
        return p

    def log(self, what, **more): self.data["log"].append({"what": what, **more})
    def graph(self, blueprint, graph): return self.data["blueprints"][blueprint]["graphs"][graph]

    def create(self, blueprint):
        self.data["blueprints"][blueprint] = {"old": False, "graphs": {"EventGraph": {"nodes": {}, "wires": []}}}
        self.log("create", blueprint=blueprint)

    def add_node(self, blueprint, graph, kind, title, x=0, y=0):
        nodes = self.graph(blueprint, graph)["nodes"]
        name = next(n for n in ("K2Node_%s_%d" % (kind, i) for i in range(9999)) if n not in nodes)
        nodes[name] = {"title": title, "x": int(x), "y": int(y)}
        self.log("add_node", blueprint=blueprint, graph=graph, node=name, x=int(x), y=int(y))
        return name

    def connect(self, blueprint, graph, a, pin_a, b, pin_b):
        g = self.graph(blueprint, graph)
        for n in (a, b):
            if n not in g["nodes"]: raise SystemExit("no node %s in %s" % (n, graph))
        g["wires"].append([a, pin_a, b, pin_b])
        self.log("connect", blueprint=blueprint, graph=graph, nodes=[a, b])

    def disconnect(self, blueprint, graph, a, b):
        g = self.graph(blueprint, graph)
        g["wires"] = [w for w in g["wires"] if {w[0], w[2]} != {a, b}]
        self.log("disconnect", blueprint=blueprint, graph=graph, nodes=[a, b])

    def remove_node(self, blueprint, graph, node):
        g = self.graph(blueprint, graph)
        near = sorted({n for w in g["wires"] if node in (w[0], w[2]) for n in (w[0], w[2])} - {node})
        del g["nodes"][node]
        g["wires"] = [w for w in g["wires"] if node not in (w[0], w[2])]
        self.log("remove_node", blueprint=blueprint, graph=graph, node=node, near=near)


class Name(str): pass


class Asset:
    def __init__(self, path): self.path = path
    def get_name(self): return Name(self.path.split("/")[-1])
    def get_path_name(self): return "%s.%s" % (self.path, self.get_name())


class Graph:
    def __init__(self, blueprint, name): self.blueprint, self.name = blueprint, name
    def get_name(self): return Name(self.name)
    def get_path_name(self): return "%s:%s" % (Asset(self.blueprint).get_path_name(), self.name)


class Node:
    def __init__(self, graph, name): self.graph, self.name = graph, name
    def get_name(self): return Name(self.name)


def fake_unreal(project):
    """The module `unreal`: load_asset, find_object, load_object and UnspaghettiLibrary."""
    functions, fields = library()
    module = types.ModuleType("unreal")

    def load_asset(path):
        path = path.split(".")[0]
        return Asset(path) if path in project.data["blueprints"] else None

    def find_object(outer, name, type=None, follow_redirectors=True):
        if outer is None:
            m = re.fullmatch(r"([^.:]+)(?:\.[^.:]+)?(?::([^.]+)(?:\.(.+))?)?", name)
            if not m or m.group(1) not in project.data["blueprints"]: return None
            path, graph, node = m.groups()
            if not graph: return Asset(path)
            if graph not in project.data["blueprints"][path]["graphs"]: return None
            return Graph(path, graph) if not node else find_object(Graph(path, graph), node)
        if isinstance(outer, Asset): return Graph(outer.path, name) if name in project.data["blueprints"][outer.path]["graphs"] else None
        return Node(outer, name) if name in project.graph(outer.blueprint, outer.name)["nodes"] else None

    def report(graph, message):
        made = types.SimpleNamespace(**{f: 0 for f in fields})
        made.tidied, made.left_alone, made.logic_same, made.graph, made.message = True, False, True, graph, "%s: %s Logic unchanged." % (graph, message)
        return made

    def answer(name, args):
        if name == "get_graphs": return [Graph(args[0].path, g) for g in project.data["blueprints"][args[0].path]["graphs"]]
        if name == "tidy_events":
            graph, nodes = args
            if not isinstance(graph, Graph) or not all(isinstance(n, Node) for n in nodes): raise TypeError("tidy_events: needs a graph and a list of nodes")
            project.log(name, blueprint=graph.blueprint, graph=graph.name, nodes=[n.name for n in nodes])
            return report(graph.name, "%d nodes tidied in 0.01 s, the others only made room." % len(nodes))
        if name == "tidy_blueprint":
            if not isinstance(args[0], Asset): raise TypeError("tidy_blueprint: needs a Blueprint")
            project.log(name, blueprint=args[0].path)
            return [report(g, "%d nodes in 0.01 s. Overlaps -> 0." % len(d["nodes"])) for g, d in project.data["blueprints"][args[0].path]["graphs"].items()]
        project.log(name, args=[getattr(a, "path", getattr(a, "name", str(a))) for a in args])
        return report(getattr(args[0], "name", ""), "done.") if args else None

    def function(name, fewest, most):
        def call(*args):
            if not fewest <= len(args) <= most: raise TypeError("%s() takes %d to %d arguments, got %d" % (name, fewest, most, len(args)))
            return answer(name, args)
        return staticmethod(call)

    module.UnspaghettiLibrary = type("UnspaghettiLibrary", (), {n: function(n, *c) for n, c in functions.items()})
    module.load_asset, module.find_object, module.load_object = load_asset, find_object, find_object
    module.log = print
    return module


def execute_python(project, code, name="<execute_python>"):
    before, sys.modules["unreal"] = sys.modules.get("unreal"), fake_unreal(project)
    try: exec(compile(code, name, "exec"), {"__name__": "__main__"})
    finally:
        if before: sys.modules["unreal"] = before
        else: del sys.modules["unreal"]


def main(args):
    if not args: raise SystemExit(__doc__)
    what, rest = args[0], args[1:]
    if what == "new": project = Project.new(); print("BP_Door is there: /Game/Blueprints/BP_Door")
    else:
        project = Project(json.load(open(STATE, encoding="utf-8")))
        if what == "show": print(json.dumps(project.data["blueprints"][rest[0]]["graphs"], indent=1))
        elif what in ("compile", "save"): project.log(what, blueprint=rest[0]); print(what, "ok, 0 errors")
        elif what == "add_node": print("nodeName", project.add_node(*rest))
        elif what == "execute_python": execute_python(project, open(rest[0], encoding="utf-8").read(), rest[0])
        elif what in ("create", "connect", "disconnect", "remove_node"): getattr(project, what)(*rest); print("ok")
        else: raise SystemExit("unknown command: " + what)
    with open(STATE, "w", encoding="utf-8") as f: json.dump(project.data, f, indent=1)


if __name__ == "__main__": main(sys.argv[1:])
