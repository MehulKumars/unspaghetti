"""Writes an invented Blueprint, placed the way a script places nodes: a plain grid, in the order they were made.

    python make_example.py player > player.txt
    python make_example.py door > door.txt
    python make_example.py material > material.txt
"""
import sys

nodes, pins, wires = [], [], []


def node(title, ins="", outs="", flags="-", rank=7, calls=-1, gist=""):
    """ins / outs: names separated by commas; a leading > marks an execution pin."""
    a = [p for p in ins.split(",") if p]
    b = [p for p in outs.split(",") if p]
    letters = max([len(title) * 8 + 40] + [(len(a[i]) if i < len(a) else 0) * 7 + (len(b[i]) if i < len(b) else 0) * 7 + 70 for i in range(max(len(a), len(b)))])
    pure = not any(p[0] == ">" for p in a + b)
    top = 34 if not pure else 28
    k = len(nodes)
    nodes.append([title, int(letters), top + 24 * max(len(a), len(b)) + 8, flags, rank, calls, gist])
    where = {}
    for side, names in (("i", a), ("o", b)):
        for row, name in enumerate(names):
            x = name[0] == ">"
            name = name.lstrip(">")
            f = ("o" if side == "o" else "") + ("x" if x else "") or "-"
            where[side + name] = len(pins)
            pins.append((k, f, top + 12 + 24 * row, "" if name in ("in", "then") else name))
    return where


def go(*chain):
    """Connects execution from one node to the next; ("name", node) picks an output other than 'then'."""
    last = None
    for c in chain:
        name, n = c if isinstance(c, tuple) else ("then", c)
        if last is not None:
            wires.append((last, n["iin"]))
        last = n.get("o" + name)


def put(a, name, b, to):
    wires.append((a["o" + name], b["i" + to]))


call = lambda t, i="", o="": node(t, ">in," + i, ">then" + ("," + o if o else ""))
setv = lambda t, k="Value": node("Set " + t, ">in," + k, ">then,Out", gist="set " + t)
get = lambda t: node("Get " + t, "", t)
branch = lambda: node("Branch", ">in,Condition", ">True,>False")

def player():
    """Movement, stamina, a torch, looking at things, damage and death."""
    begin = node("Event BeginPlay", "", ">then", "e", 0)
    tick = node("Event Tick", "", ">then,Delta Seconds", "e", 1)
    sprint = node("InputAction Sprint", "", ">Pressed,>Released,Key", "e", 2)
    use = node("InputAction Interact", "", ">Pressed,>Released,Key", "e", 2)
    hurt = node("Event AnyDamage", "", ">then,Damage,Causer", "e", 3)
    die = node("Die", "", ">then", "e", 4, 1)

    health, stamina, max_stamina, speed, fast, tired, light, hud = [get(n) for n in ("Health", "Stamina", "Max Stamina", "Walk Speed", "Sprint Speed", "Is Tired", "Flashlight", "HUD")]
    move, camera, target, battery = [get(n) for n in ("Character Movement", "Camera", "Looked At", "Battery")]

    s_health = setv("Health")
    new_hud = call("Create Widget", "Class,Owning Player", "Return Value")
    s_hud = setv("HUD")
    add = call("Add to Viewport", "Target")
    s_stam = setv("Stamina")
    fade = call("Start Camera Fade", "Target,From,To,Duration")
    pc = node("Get Player Controller", "Index", "Return Value")
    cam = node("Get Player Camera Manager", "Index", "Return Value")
    go(begin, s_health, s_stam, new_hud, s_hud, add, fade)
    put(max_stamina, "Max Stamina", s_stam, "Value"); put(pc, "Return Value", new_hud, "Owning Player"); put(new_hud, "Return Value", s_hud, "Value"); put(s_hud, "Out", add, "Target"); put(cam, "Return Value", fade, "Target")

    seq = node("Sequence", ">in", ">Then 0,>Then 1,>Then 2", "s")
    moving = node("Vector Length", "A", "Return Value"); vel = node("Get Velocity", "Target", "Return Value"); more = node(">", "A,B", "Result"); both = node("AND", "A,B", "Result"); running = get("Is Sprinting")
    b_run = branch(); drain = node("Subtract", "A,B", "Result"); fill = node("Add", "A,B", "Result"); times = node("Multiply", "A,B", "Result"); clamp1 = node("Clamp", "Value,Min,Max", "Return Value"); clamp2 = node("Clamp", "Value,Min,Max", "Return Value")
    s1, s2 = setv("Stamina"), setv("Stamina"); low = node("<=", "A,B", "Result"); b_low = branch(); s_tired = setv("Is Tired"); slow = call("Set Max Walk Speed", "Target,Value")
    go(tick, seq); go(("Then 0", seq), ("True", b_run), s1, ("True", b_low), s_tired, slow); wires.append((b_run["oFalse"], s2["iin"]))
    put(vel, "Return Value", moving, "A"); put(moving, "Return Value", more, "A"); put(more, "Result", both, "A"); put(running, "Is Sprinting", both, "B"); put(both, "Result", b_run, "Condition")
    put(tick, "Delta Seconds", times, "A"); put(stamina, "Stamina", drain, "A"); put(times, "Result", drain, "B"); put(drain, "Result", clamp1, "Value"); put(max_stamina, "Max Stamina", clamp1, "Max"); put(clamp1, "Return Value", s1, "Value")
    put(stamina, "Stamina", fill, "A"); put(times, "Result", fill, "B"); put(fill, "Result", clamp2, "Value"); put(max_stamina, "Max Stamina", clamp2, "Max"); put(clamp2, "Return Value", s2, "Value")
    put(s1, "Out", low, "A"); put(low, "Result", b_low, "Condition"); put(move, "Character Movement", slow, "Target"); put(speed, "Walk Speed", slow, "Value")

    trace = call("Line Trace By Channel", "Start,End,Channel", "Out Hit,Return Value"); start = node("Get World Location", "Target", "Return Value"); fwd = node("Get Forward Vector", "Target", "Return Value"); far = node("Multiply", "A,B", "Result"); end = node("Add", "A,B", "Result")
    hit = node("Break Hit Result", "Hit", "Blocking Hit,Location,Hit Actor"); b_hit = branch(); s_t, s_n = setv("Looked At"), setv("Looked At"); prompt, hide = call("Show Prompt", "Target,Actor"), call("Hide Prompt", "Target")
    go(("Then 1", seq), trace, ("True", b_hit), s_t, prompt); go(("False", b_hit), s_n, hide)
    put(camera, "Camera", start, "Target"); put(camera, "Camera", fwd, "Target"); put(fwd, "Return Value", far, "A"); put(start, "Return Value", end, "A"); put(far, "Result", end, "B"); put(start, "Return Value", trace, "Start"); put(end, "Result", trace, "End")
    put(trace, "Out Hit", hit, "Hit"); put(trace, "Return Value", b_hit, "Condition"); put(hit, "Hit Actor", s_t, "Value"); put(hud, "HUD", prompt, "Target"); put(s_t, "Out", prompt, "Actor"); put(hud, "HUD", hide, "Target")

    vis = node("Is Visible", "Target", "Return Value"); b_lit = branch(); less = node("Subtract", "A,B", "Result"); s_bat = setv("Battery"); empty = node("<=", "A,B", "Result"); b_empty = branch(); off = call("Set Visibility", "Target,New Visibility"); bar = call("Set Battery Bar", "Target,Percent"); drain2 = node("Multiply", "A,B", "Result")
    go(("Then 2", seq), ("True", b_lit), s_bat, bar, ("True", b_empty), off)
    put(light, "Flashlight", vis, "Target"); put(vis, "Return Value", b_lit, "Condition"); put(tick, "Delta Seconds", drain2, "A"); put(battery, "Battery", less, "A"); put(drain2, "Result", less, "B"); put(less, "Result", s_bat, "Value"); put(hud, "HUD", bar, "Target"); put(s_bat, "Out", bar, "Percent"); put(s_bat, "Out", empty, "A"); put(empty, "Result", b_empty, "Condition"); put(light, "Flashlight", off, "Target")

    b_can = branch(); no = node("NOT", "A", "Result"); s_run, s_stop = setv("Is Sprinting"), setv("Is Sprinting"); quick, walk = call("Set Max Walk Speed", "Target,Value"), call("Set Max Walk Speed", "Target,Value"); breath = call("Play Sound 2D", "Sound")
    go(("Pressed", sprint), ("True", b_can), s_run, quick); go(("Released", sprint), s_stop, walk, breath)
    put(tired, "Is Tired", no, "A"); put(no, "Result", b_can, "Condition"); put(move, "Character Movement", quick, "Target"); put(fast, "Sprint Speed", quick, "Value"); put(move, "Character Movement", walk, "Target"); put(speed, "Walk Speed", walk, "Value")

    ok = node("Is Valid", ">in,Object", ">Is Valid,>Is Not Valid"); inter = call("Interact", "Target,By"); click, dull = call("Play Sound 2D", "Sound"), call("Play Sound 2D", "Sound"); me = node("Self", "", "self")
    go(("Pressed", use), ("Is Valid", ok), inter, click); wires.append((ok["oIs Not Valid"], dull["iin"]))
    put(target, "Looked At", ok, "Object"); put(target, "Looked At", inter, "Target"); put(me, "self", inter, "By")

    take = node("Subtract", "A,B", "Result"); cl = node("Clamp", "Value,Min,Max", "Return Value"); s_h = setv("Health"); red = call("Show Blood", "Target,Amount"); shake = call("Start Camera Shake", "Target,Class,Scale"); zero = node("<=", "A,B", "Result"); b_dead = branch(); c_die = node("Die", ">in,Target", ">then"); 
    go(hurt, s_h, red, shake, ("True", b_dead), c_die)
    put(health, "Health", take, "A"); put(hurt, "Damage", take, "B"); put(take, "Result", cl, "Value"); put(cl, "Return Value", s_h, "Value"); put(hud, "HUD", red, "Target"); put(hurt, "Damage", red, "Amount"); put(cam, "Return Value", shake, "Target"); put(s_h, "Out", zero, "A"); put(zero, "Result", b_dead, "Condition")

    stop = call("Disable Movement", "Target"); dark = call("Start Camera Fade", "Target,From,To,Duration"); wait = node("Delay", ">in,Duration", ">then"); again = call("Open Level", "Level Name")
    name = node("Get Current Level Name", "World", "Return Value")
    go(die, stop, dark, wait, again); put(move, "Character Movement", stop, "Target"); put(cam, "Return Value", dark, "Target"); put(name, "Return Value", again, "Level Name")

    old = call("Print String", "In String"); old2 = call("Set Actor Location", "New Location"); go(old, old2)       # left over, nothing calls it


def door():
    """A small door: opens, closes, says when it is locked."""
    begin = node("Event BeginPlay", "", ">then", "e", 0)
    use = node("InputAction Interact", "", ">Pressed,>Released,Key", "e", 2)
    rot, s_start = node("Get Actor Rotation", "Target", "Return Value"), setv("Start Rotation")
    locked, b_locked = get("Is Locked"), branch()
    hud, hint, no = get("HUD"), call("Show Hint", "Target,Text"), call("Play Sound", "Sound,Location")
    is_open, flip, s_open = get("Is Open"), node("NOT", "A", "Result"), setv("Is Open")
    creak, here = call("Play Sound", "Sound,Location"), node("Get Actor Location", "Target", "Return Value")
    line = node("Door Timeline", ">Play,>Reverse", ">Update,>Finished,Alpha", "s")
    turn, mesh = call("Set Relative Rotation", "Target,New Rotation"), get("Door Mesh")
    lerp, start, end = node("Lerp (Rotator)", "A,B,Alpha", "Return Value"), get("Start Rotation"), get("Open Rotation")
    done = call("Save Door", "Target,Is Open")
    saver = get("Save Manager")
    old = call("Print String", "In String")
    glow = call("Set Render Custom Depth", "Target,Value")
    go(begin, s_start)
    go(("Pressed", use), ("True", b_locked), hint, no)
    wires.append((b_locked["oFalse"], s_open["iin"]))
    go(s_open, creak)
    wires.append((creak["othen"], line["iPlay"]))
    wires.append((line["oUpdate"], turn["iin"]))
    wires.append((line["oFinished"], glow["iin"]))
    go(glow, done)
    put(rot, "Return Value", s_start, "Value"); put(locked, "Is Locked", b_locked, "Condition"); put(hud, "HUD", hint, "Target")
    put(is_open, "Is Open", flip, "A"); put(flip, "Result", s_open, "Value"); put(here, "Return Value", creak, "Location"); put(here, "Return Value", no, "Location")
    put(mesh, "Door Mesh", turn, "Target"); put(mesh, "Door Mesh", glow, "Target"); put(start, "Start Rotation", lerp, "A"); put(end, "Open Rotation", lerp, "B"); put(line, "Alpha", lerp, "Alpha"); put(lerp, "Return Value", turn, "New Rotation")
    put(saver, "Save Manager", done, "Target"); put(s_open, "Out", done, "Is Open")


boxes = []      # title, the nodes inside


def material():
    """Wet rock with moss: three boxes somebody made, a few loose nodes, one leftover. No execution line."""
    value = lambda t: node(t, "", "Value")
    tex = lambda t: node(t, "UVs", "RGB,R,G,B,A")
    mul = lambda: node("Multiply", "A,B", "Result")
    lerp = lambda: node("Lerp", "A,B,Alpha", "Result")
    out = node("M_WetRock", "Base Color,Metallic,Specular,Roughness,Normal,Ambient Occlusion,World Position Offset", "", "f")

    uv, tiling, tiled = node("Texture Coordinate", "", "UV"), value("Tiling"), mul()
    put(uv, "UV", tiled, "A"); put(tiling, "Value", tiled, "B")
    first = len(nodes)
    rock, tint, tinted, macro, macro_uv, macro_size, strength, shade, shaded = tex("Rock Color"), value("Rock Tint"), mul(), tex("Macro Variation"), mul(), value("Macro Size"), value("Macro Strength"), lerp(), mul()
    one = value("1")
    put(tiled, "Result", rock, "UVs"); put(rock, "RGB", tinted, "A"); put(tint, "Value", tinted, "B"); put(uv, "UV", macro_uv, "A"); put(macro_size, "Value", macro_uv, "B"); put(macro_uv, "Result", macro, "UVs")
    put(one, "Value", shade, "A"); put(macro, "R", shade, "B"); put(strength, "Value", shade, "Alpha"); put(tinted, "Result", shaded, "A"); put(shade, "Result", shaded, "B")
    boxes.append(("Rock", list(range(first, len(nodes)))))
    first = len(nodes)
    up, mask, sharp, power, clean, moss, amount, scaled = node("Vertex Normal WS", "", "Normal"), node("Mask (B)", "In", "Out"), value("Moss Sharpness"), node("Power", "Base,Exp", "Result"), node("Saturate", "In", "Out"), tex("Moss Color"), value("Moss Amount"), mul()
    put(up, "Normal", mask, "In"); put(mask, "Out", scaled, "A"); put(amount, "Value", scaled, "B"); put(scaled, "Result", clean, "In"); put(clean, "Out", power, "Base"); put(sharp, "Value", power, "Exp"); put(tiled, "Result", moss, "UVs")
    boxes.append(("Moss on top", list(range(first, len(nodes)))))
    first = len(nodes)
    wet, height, level, soft, step, dark, darker, gloss, rough = value("Wetness"), node("Absolute World Position", "", "XYZ"), value("Water Level"), value("Edge Softness"), node("SmoothStep", "Min,Max,Value", "Result"), value("Wet Darkening"), lerp(), value("Wet Roughness"), lerp()
    z, both, edge = node("Mask (B)", "In", "Out"), mul(), node("Add", "A,B", "Result")
    put(height, "XYZ", z, "In"); put(level, "Value", step, "Min"); put(level, "Value", edge, "A"); put(soft, "Value", edge, "B"); put(edge, "Result", step, "Max"); put(z, "Out", step, "Value"); put(step, "Result", both, "A"); put(wet, "Value", both, "B")
    put(dark, "Value", darker, "B"); put(both, "Result", darker, "Alpha"); put(gloss, "Value", rough, "B"); put(both, "Result", rough, "Alpha")
    boxes.append(("Wet below the water line", list(range(first, len(nodes)))))

    mixed, final, white = lerp(), mul(), value("1")
    normal, moss_n, blend, flat, wet_n = tex("Rock Normal"), tex("Moss Normal"), lerp(), value("Flat Normal"), lerp()
    packed = tex("Rock ORM")
    put(shaded, "Result", mixed, "A"); put(moss, "RGB", mixed, "B"); put(power, "Result", mixed, "Alpha"); put(white, "Value", darker, "A"); put(mixed, "Result", final, "A"); put(darker, "Result", final, "B"); put(final, "Result", out, "Base Color")
    put(tiled, "Result", normal, "UVs"); put(tiled, "Result", moss_n, "UVs"); put(tiled, "Result", packed, "UVs"); put(normal, "RGB", blend, "A"); put(moss_n, "RGB", blend, "B"); put(power, "Result", blend, "Alpha"); put(blend, "Result", wet_n, "A"); put(flat, "Value", wet_n, "B"); put(both, "Result", wet_n, "Alpha"); put(wet_n, "Result", out, "Normal")
    put(packed, "R", out, "Ambient Occlusion"); put(packed, "G", rough, "A"); put(packed, "B", out, "Metallic"); put(rough, "Result", out, "Roughness")
    old, old_tint, old_mul = tex("Old Rock Color"), value("Old Tint"), mul()
    put(old, "RGB", old_mul, "A"); put(old_tint, "Value", old_mul, "B")


which = sys.argv[1] if len(sys.argv) > 1 else "player"
{"player": player, "door": door, "material": material}[which]()
wide, across, down = (13, 300, 150) if which == "player" else (6, 250, 130)
order = sorted(range(len(nodes)), key=lambda i: (i * 37) % 11 * 100 + i)       # made in an order nobody can follow
place = {n: (240 + across * (k % wide), 200 + down * (k // wide)) for k, n in enumerate(order)}
if boxes:       # every box gets its own untidy corner, the rest stands around
    inside, corner = {n for _, members in boxes for n in members}, 0
    for title, members in boxes:
        members = sorted(members, key=lambda i: (i * 7) % 5 * 100 + i)
        x, y, rows = 240 + 980 * (corner % 2), 200 + 700 * (corner // 2), (len(members) + 3) // 4
        for k, n in enumerate(members):
            place[n] = (x + 40 + 220 * (k % 4), y + 60 + 140 * (k // 4))
        corner += 1
        nodes.append([title, 960, 90 + 160 * rows, "c", 7, -1, ""])
        place[len(nodes) - 1] = (x, y)
    x, y = 240 + 980 * (corner % 2), 200 + 700 * (corner // 2)
    for k, n in enumerate(i for i in order if i not in inside):
        place[n] = (x + 230 * (k % 4), y + 140 * (k // 4))
    place[0] = (2300, 900)
out = ["graph flow" if boxes else "graph"]
out += ["node %d %d %d %d %s %d %d 18\t%s\t%s" % (*place[i], w, h, f, r, c, t, g) for i, (t, w, h, f, r, c, g) in enumerate(nodes)]
out += ["pin %d %s %d\t%s" % p for p in pins] + ["wire %d %d" % w for w in wires] + ["end"]
sys.stdout.write("\n".join(out) + "\n")
