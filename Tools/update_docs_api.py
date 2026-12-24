#!/usr/bin/env python3
# update_docs_api.py - refreshes the scripting API pages (the "Code" tab's API section) of docs/index.html:
# a C++ page and a Lua page for each part of Brickgamelibs (the C++ / Lua switch in the sidebar picks which).
#
# It reads the function lists straight from the engine's code, so the docs match what scripts can call:
#   C++:  Templates/Baseplate/Plugins/Brickgamelibs/*.h  (+ Engine/Core/Input.h, Log.h)
#   Lua:  Templates/Baseplate/Plugins/Brickgamelibs/Lua/*.cpp, Plugins/Scripting/LuaScript.cpp
#         (each Lua function's arguments and results come from what its binding reads and pushes; the
#         argument names and comments come from the C++ function with the same name)
# and rewrites everything between <!-- API:BEGIN --> and <!-- API:END --> in docs/index.html.
# The rest of the page (the guides and the Wiki) is written by hand and isn't touched.
#
# Run after changing Brickgamelibs:   python3 Tools/update_docs_api.py
# Needs only Python 3 (no packages).
import glob, html, os, re, sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
LIBS = os.path.join(ROOT, "Templates/Baseplate/Plugins/Brickgamelibs")
PAGE = os.path.join(ROOT, "docs/index.html")

# Sidebar groups, in order: (group, [(name, one-line description)])
GROUPS = [
    ("Bricks", [
        ("Bricks",        "Find, spawn, clone and destroy bricks in the playing scene."),
        ("BrickObjects",  "A brick's name, id, active state, and whether it's empty."),
        ("Transforms",    "Position, rotation, scale, parenting, directions and space conversion. \"Local\" = relative to the parent brick; without \"Local\" = world space. Rotations are Euler degrees, like the Inspector."),
    ]),
    ("Components", [
        ("Comps",         "Any component: get, add, remove, enable - and any Inspector field of any component by the name shown in the Inspector."),
        ("Scripts",       "Lua scripts from C++ (Play mode): read and set their variables, call their functions."),
        ("Materials",     "Shader, colors, values, textures (images or .stex), blend mode, transparency layer, .mat files."),
        ("MeshRenderers", "Shape, model, visibility, shadows, plus material shortcuts."),
        ("Cameras",       "The main camera, field of view, orthographic, clip planes, screen <-> world."),
        ("Lights",        "Type, color, intensity, range, spot cone and shadows."),
        ("Skins",         "Skinmesh + Skin Skeleton: the foundation, bones by name or index, pose."),
        ("Scenes",        "Scene Settings: sky, background, ambient light, fog, baking, post processing."),
    ]),
    ("Physics", [
        ("Bodies",        "Dynamic Bone (rigidbody): velocity, forces, impulses, mass, gravity, kinematic."),
        ("Colliders",     "Trigger, bounciness, friction, size, bounds and overlaps."),
        ("Physics",       "Ray casts and overlap tests against the scene's colliders."),
        ("Characters",    "The Character Controller: walk, jump, stand on slopes and stairs."),
    ]),
    ("Media and effects", [
        ("Sounds",           "Sound components and one-shot sounds."),
        ("AnimatedTextures", "Videos and GIFs playing into a Stream Texture."),
        ("ParticleSystems",  "Play, stop and emit particles, and change the main settings."),
        ("Animators",        "Animator parameters and states (Animation Controllers)."),
    ]),
    ("UI and windows", [
        ("UI",            "UI layers and elements, found by path (\"HUD/TopBar/Score\"): text, images, buttons, sliders, events."),
        ("Popups",        "Window Popups - a second scene in its own window."),
        ("GameData",      "Values shared by every scene (main + popup windows) and by C++ and Lua, with save files."),
    ]),
    ("Utilities", [
        ("Timers",        "Run code later or repeatedly."),
        ("Input",         "Keyboard and mouse."),
        ("Log",           "Messages in the editor's Logs panel (and the log file)."),
        ("GPU",           "Which graphics API and card the game runs on, triple buffering and the FPS limit."),
        ("Quality",       "The game's graphics settings (Settings.json): for a settings menu."),
        ("Mathf",         "Small math helpers, named like Unity's Mathf."),
        ("Random",        "Random numbers, points and colors."),
    ]),
]

EXTRA = {   # notes shown under a page's description
    "Physics": "<p><code>RaycastHit</code> has <code>brick</code>, <code>collider</code>, <code>point</code> (vec3), "
               "<code>distance</code> and <code>normal</code> (vec3: which way the surface faces). Lua: <code>local hit = Physics.Raycast(origin, dir, 50)</code> returns a table with "
               "<code>brick</code>, <code>point</code>, <code>distance</code> and <code>normal</code>, or <code>nil</code> when nothing was hit.</p>",
    "Quality": "<p>Needs <code>#include \"Project/Quality.h\"</code>. Names: <code>\"Render Scale\"</code>, <code>\"Shadows\"</code>, "
               "<code>\"Bloom\"</code>, <code>\"Triple Buffering\"</code>, <code>\"FPS Limit\"</code> ... (<code>Names()</code> lists them). "
               "See <a href=\"#wiki/quality\">Graphics quality</a>.</p>",
    "Comps": "<p><code>GetField</code> returns a <code>FieldValue</code>: <code>v.As&lt;float&gt;()</code>, "
             "<code>v.As&lt;vec3&gt;()</code>, <code>v.As&lt;std::string&gt;()</code> ... "
             "<code>Field&lt;T&gt;(b, component, field, fallback)</code> does both in one go. "
             "See <a href=\"#code/any-field\">Reaching any field</a>.</p>",
    "Input": "<p>Keys: <code>Key::A</code> ... <code>Key::Z</code>, <code>Num0</code> ... <code>Num9</code>, <code>Space</code>, "
             "<code>Enter</code>, <code>Escape</code>, <code>Tab</code>, <code>Backspace</code>, <code>LeftShift</code>, "
             "<code>LeftCtrl</code>, <code>LeftAlt</code>, <code>Up</code>, <code>Down</code>, <code>Left</code>, "
             "<code>Right</code>. Lua: <code>Key.Space</code>.</p>",
    "Log": "<p><code>Log::Info</code> takes printf-style text: <code>Log::Info(\"score %d\", score)</code>. "
           "<code>printf</code> and <code>std::cout</code> show up as info too, <code>stderr</code> as errors. "
           "Lua: <code>Log.Info(\"score \" .. score)</code> or <code>print(...)</code>.</p>",
}


LUA_EXTRA = {   # notes on the Lua pages
    "Bricks": "<p>Every function that takes a brick first also works as a method: <code>b:Destroy(3)</code>. "
              "Lists count from 1. Components are named by text: <code>Bricks.FindAll(\"Light\")</code>.</p>",
    "Transforms": "<p>Also as methods on a brick: <code>brick:Rotate(vec3(0, 90 * dt, 0))</code>, "
                  "<code>brick:GetPosition()</code>. Children count from 1.</p>",
    "Comps": "<p>Components are named by text: <code>Comps.Add(b, \"DynamicBone\")</code>. A dropdown field also returns its "
             "option's name: <code>local t, name = Comps.GetField(b, \"Light\", \"Type\")</code>. List elements count from 1: "
             "<code>\"Bones[1].Rotation\"</code>. See <a href=\"#code/any-field\">Reaching any field</a>.</p>",
    "Scripts": "<p><code>Scripts.Get(b, \"Orbiter\")</code> returns the globals of the Orbiter script on brick b "
               "(read and change them, call its functions), or <code>nil</code>. Data for every script: the <code>Shared</code> table.</p>",
    "Physics": "<p><code>Physics.Raycast</code> returns a table with <code>brick</code>, <code>point</code>, "
               "<code>distance</code> and <code>normal</code> (which way the surface faces), or <code>nil</code> when nothing was hit.</p>",
    "UI": "<p>An <i>element</i> is its path (<code>\"HUD/TopBar/Score\"</code>) or the number <code>UI.Find</code> returns. "
          "UI works in Play mode.</p>",
    "Input": "<p>Keys: <code>Key.A</code> ... <code>Key.Z</code>, <code>Key.Num0</code> ... <code>Key.Num9</code>, <code>Space</code>, "
             "<code>Enter</code>, <code>Escape</code>, <code>Tab</code>, <code>Backspace</code>, <code>LeftShift</code>, "
             "<code>LeftCtrl</code>, <code>LeftAlt</code>, <code>Up</code>, <code>Down</code>, <code>Left</code>, <code>Right</code>. "
             "Mouse buttons: 0 left, 1 right, 2 middle.</p>",
    "Log": "<p>Every argument is turned into text and joined: <code>Log.Warn(\"speed\", speed)</code>. "
           "<code>print(...)</code> is the same as <code>Log.Info</code>.</p>",
}
LUA_EXTRA["Characters"] = ("<p>The brick needs a <b>Character Controller</b>. <code>Characters.Move</code> returns what it touched: "
                           "<code>hit.sides</code>, <code>hit.above</code>, <code>hit.below</code>. In C++ call the component: "
                           "<code>GetComponent&lt;CharacterController&gt;()-&gt;Move(motion)</code>. "
                           "See <a href=\"#wiki/characters\">Characters and hitboxes</a>.</p>")
LUA_EXTRA["Quality"] = ("<p><code>Quality.Get</code> gives a number or true / false, or <code>nil</code> when there's no such setting. Names: "
                        "<code>\"Render Scale\"</code>, <code>\"Shadows\"</code>, <code>\"Bloom\"</code>, <code>\"Triple Buffering\"</code>, "
                        "<code>\"FPS Limit\"</code> ... (<code>Quality.Names()</code>). See <a href=\"#wiki/quality\">Graphics quality</a>.</p>")
LUA_COMMENTS = {   # Lua functions with no C++ function of the same name to take a comment from
    ("Characters", "Move"): "moves it by motion (meters), stopped by walls, floors and steps",
    ("Characters", "IsGrounded"): "is it standing on something?",
    ("Characters", "Jump"): "upward speed (meters a second)",
    ("Characters", "Teleport"): "puts it there at once, through everything",
    ("Quality", "Get"): "one setting by its Settings.json name",
    ("Quality", "Hardware"): "what this computer has, as text",
}
LUA_DESC = {"Scripts": "Another Lua script on a brick: its variables and functions."}


def read(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


def end_of_params(d):
    i = d.find("(")
    depth = 0
    for j in range(i, len(d)):
        if d[j] == "(":
            depth += 1
        elif d[j] == ")":
            depth -= 1
            if depth == 0:
                return j
    return len(d) - 1


def clean(decl):
    """'static vec3 GetPosition(const Brick* b) { ... }' -> 'vec3 GetPosition(const Brick* b)'"""
    end = end_of_params(decl)
    tail = decl[end + 1:]
    sig = decl[:end + 1] + (" const" if re.match(r"\s*const\b", tail) else "")
    sig = re.sub(r"\bstatic\s+", "", sig)
    sig = re.sub(r"\s*BE_PRINTF_FORMAT\(.*?\)", "", sig)
    return re.sub(r"\s+", " ", sig).strip()


def fn_name(sig):
    return re.findall(r"(\w+)\s*\(", sig[:end_of_params(sig) + 1])[0]


def cpp_structs(path, only=None):
    """{struct: [(section, signature, comment)]} for every 'static' function of each struct in a header."""
    out = {}
    cur, depth, section, buf, bufc, pending = None, 0, "", "", "", ""
    for raw in read(path).split("\n"):
        s = raw.strip()
        if cur is None:
            m = re.match(r"(?:struct|class)\s+(\w+)\s*(?::[^{]*)?\{\s*$", s)
            if m and (only is None or m.group(1) in only):
                cur, depth, section, pending = m.group(1), 1, "", ""
                out.setdefault(cur, [])
            continue
        if not buf:
            depth += s.count("{") - s.count("}")
            if depth <= 0:
                cur = None
                continue
        if not s:
            pending = ""
            continue
        sm = re.match(r"//\s*-{2,}\s*(.*?)\s*-{2,}\s*$", s)
        if sm:
            section, pending = sm.group(1), ""
            continue
        if s.startswith("//") and not buf:
            pending = (pending + " " + s.lstrip("/ ").strip()).strip()
            continue
        if buf or s.startswith("static ") or s.startswith("template"):
            code, _, comment = s.partition("//")
            buf = (buf + " " + code.strip()).strip()
            bufc = (bufc + " " + comment.strip()).strip()
            if buf.startswith("template") and "(" not in buf:
                continue
            if "(" in buf and (buf.endswith(";") or "{" in buf[end_of_params(buf):]):
                if "static " in buf:
                    out[cur].append((section, clean(buf), bufc or pending))
                buf, bufc, pending = "", "", ""
            elif buf.endswith(";"):
                buf, bufc = "", ""
            continue
    return out


# Lua: what each binding reads from its arguments and pushes as results tells its signature
LUA_ARG = {
    "CheckBrick": "brick", "CheckCharacter": "brick", "OptBrick": "brick", "CheckString": "string", "OptString": "string", "luaL_checkstring": "string",
    "luaL_checklstring": "string", "lua_tostring": "string", "luaL_tolstring": "any", "CheckFloat": "number",
    "OptFloat": "number", "luaL_checknumber": "number", "luaL_optnumber": "number", "lua_tonumber": "number",
    "luaL_checkinteger": "integer", "luaL_optinteger": "integer", "lua_tointeger": "integer", "lua_toboolean": "boolean",
    "OptBool": "boolean", "CheckVec3": "vec3", "OptVec3": "vec3", "CheckVec2": "vec2", "CheckVec4": "color",
    "OptVec4": "color", "CheckAnyVec": "vector", "ToVec": "vector", "CheckElement": "element", "CheckKey": "Key",
    "ToFieldValue": "value", "KeepFunction": "function", "MakeCallback": "function", "TypeArg": "string", "CheckScriptPath": "string",
}
LUA_RET = {
    "PushVec3": "vec3", "lua_pushboolean": "boolean", "lua_pushnumber": "number", "lua_pushinteger": "integer",
    "PushBrick": "brick", "PushBricks": "{brick}", "PushBrickList": "{brick}", "lua_pushstring": "string",
    "PushStr": "string", "lua_pushfstring": "string", "PushVec2": "vec2", "PushVec4": "color", "PushFieldValue": "value",
    "PushFieldResult": "value", "lua_createtable": "table", "lua_newtable": "table", "PushEnvironment": "globals",
}


def braces(t, i):
    """the {...} block starting at t[i] == '{'"""
    depth = 0
    for j in range(i, len(t)):
        depth += {"{": 1, "}": -1}.get(t[j], 0)
        if depth == 0:
            return t[i:j + 1]
    return t[i:]


def lua_signature(body, helpers, nested=False):
    """({index: {types, default}}, [result types]) of one binding"""
    args, rets = {}, []
    for m in re.finditer(r"\b(\w+)\(\s*L\s*,\s*(\d+)\s*", body):
        fn, idx = m.group(1), int(m.group(2))
        call = body[m.start():m.start() + end_of_params(body[m.start():]) + 1]
        rest = call[call.index(m.group(2), len(fn)) + len(m.group(2)):-1].strip().lstrip(",").strip() or None
        if fn in LUA_ARG:
            a = args.setdefault(idx, {"types": [], "default": None})
            if LUA_ARG[fn] not in a["types"]:
                a["types"].append(LUA_ARG[fn])
            if fn.startswith(("Opt", "luaL_opt")) and rest and a["default"] is None:
                a["default"] = rest
    for m in re.finditer(r"\b(\w+)\(\s*L\b", body):
        fn = m.group(1)
        if fn in LUA_RET:
            if LUA_RET[fn] not in rets:
                rets.append(LUA_RET[fn])
        elif not nested and fn in helpers and fn not in LUA_ARG:
            a2, r2 = lua_signature(helpers[fn], helpers, True)
            for k, v in a2.items():
                a = args.setdefault(k, {"types": [], "default": None})
                a["types"] += [t for t in v["types"] if t not in a["types"]]
                a["default"] = a["default"] or v["default"]
            rets += [r for r in r2 if r not in rets]
    for m in re.finditer(r"\bBoneArg\(\s*L\s*,\s*\w+\s*,\s*(\d+)\s*\)", body):   # a bone: its name or index
        args.setdefault(int(m.group(1)), {"types": ["string", "integer"], "default": None})
    for m in re.finditer(r"\b(?:Opt\w+|luaL_opt\w+)\(\s*L\s*,\s*(\d+)\s*\)", body):   # optional, no default
        args.setdefault(int(m.group(1)), {"types": [], "default": None})["optional"] = True
    for m in re.finditer(r"lua_isnoneornil\(\s*L\s*,\s*(\d+)\s*\)", body):   # optional argument
        a = args.setdefault(int(m.group(1)), {"types": [], "default": None})
        a["optional"] = True
    if "JoinArgs(L)" in body:
        args = {0: {"types": ["..."], "default": None}}
    if "table" in rets and re.search(r"lua_(createtable|newtable)\(", body):   # a result table, or a list of strings
        rets = ["{string}"] if set(rets) <= {"table", "string"} else ["table"]
    if "lua_pushnil" in body and rets:
        rets.append("nil")
    counts = [int(n) for n in re.findall(r"return\s+(\d+)\s*;", body)]
    if counts and max(counts) > 1 and "nil" not in rets:   # several results, in the order they're pushed
        pushed = [LUA_RET[m.group(1)] for m in re.finditer(r"\b(\w+)\(\s*L\b", body) if m.group(1) in LUA_RET]
        if len(pushed) >= max(counts) and "table" not in rets and "{string}" not in rets:
            rets = pushed[:max(counts)]
        return args, ([", ".join(rets)] if rets else [])
    return args, ([" | ".join(rets)] if rets else [])


def lua_tables():
    """{table: [(name, args, results)]} from the Lua bindings (luaL_Reg arrays handed to AddFunctions)."""
    files = glob.glob(os.path.join(LIBS, "Lua", "*.cpp"))
    files += glob.glob(os.path.join(ROOT, "Templates/Baseplate/Plugins/Scripting/LuaScript.cpp"))
    texts = [read(f) for f in files]
    arrays, tables = {}, {}
    for t in texts:
        helpers = {m.group(1): braces(t, m.end() - 1)
                   for m in re.finditer(r"static\s+[\w:]+\*?\s+(\w+)\(lua_State\*\s*L[^)]*\)\s*\{", t)}
        for m in re.finditer(r"luaL_Reg\s+(\w+)\[\]\s*=\s*\{", t):
            body, entries = braces(t, m.end() - 1), []
            for e in re.finditer(r"\{\s*\"(\w+)\"\s*,\s*", body):
                at = body[e.end():]
                if at.startswith("["):
                    fb = braces(at, at.index("{"))
                else:
                    word = re.match(r"\w+", at)
                    fb = helpers.get(word.group(0), "") if word else ""
                if e.group(1) not in [x[0] for x in entries]:
                    entries.append((e.group(1),) + lua_signature(fb, helpers))
            arrays[m.group(1)] = entries
    for t in texts:
        for m in re.finditer(r"AddFunctions\(\s*\w+\s*,\s*\"(\w+)\"\s*,\s*(?:\w+\s*\?\s*\w+\s*:\s*)?(\w+)", t):
            have = {e[0] for e in tables.get(m.group(1), [])}
            tables.setdefault(m.group(1), []).extend(e for e in arrays.get(m.group(2), []) if e[0] not in have)
    return tables


def cpp_params(sig):
    """[(name, default)] of a C++ signature"""
    inner = sig[sig.index("(") + 1:end_of_params(sig)]
    out, depth, cur = [], 0, ""
    for ch in inner + ",":
        if ch == "," and depth == 0:
            if cur.strip() and cur.strip() != "...":
                decl, _, default = cur.partition("=")
                names = re.findall(r"\w+", decl)
                out.append((names[-1] if names else "", default.strip()))
            cur = ""
            continue
        depth += {"(": 1, "<": 1, "{": 1, ")": -1, ">": -1, "}": -1}.get(ch, 0)
        cur += ch
    return out


def lua_value(v):
    v = v.strip()
    v = {"nullptr": "nil", "true": "true", "false": "false", '""': '""'}.get(v, v)
    v = re.sub(r"(\d+\.\d*?)0*f\b", r"\1", v).replace(".f", "").rstrip(".") if re.search(r"\d", v) else v
    v = re.sub(r"(\d)\.(?=[,)\s]|$)", r"\1", v)
    return v


LUA_NAMES = {"brick": "b", "string": "name", "number": "value", "integer": "n", "boolean": "on", "vec3": "v",
             "vec2": "v", "color": "color", "element": "e", "function": "fn", "value": "value", "Key": "key"}


def lua_line(table, name, args, rets, cpp_sigs):
    """'Transforms.Translate(b: brick, delta: vec3, worldSpace: boolean = true)', ' -> vec3'"""
    if 0 in args:
        params = "..."
    else:
        n = max(args) if args else 0
        names = []
        for sig in cpp_sigs:   # the C++ overload with as many arguments (out-arguments are Lua results)
            ps = cpp_params(sig)
            ins = [p for p, decl in zip(ps, cpp_param_decls(sig)) if "const" in decl or "&" not in decl]
            names = ps if len(ps) == n else ins if len(ins) == n else names
            if names:
                break
        if not names:   # Lua leaves out trailing C++ arguments (error pointers ...): the longest overload's first names
            longest = max((cpp_params(sig) for sig in cpp_sigs), key=len, default=[])
            names = longest[:n] if len(longest) >= n else []
        parts = []
        for i in range(1, n + 1):
            a = args.get(i, {"types": ["any"], "default": None})
            typ = " | ".join(a["types"]) or "any"
            fallback = "component" if table in ("Comps", "Bricks") and a["types"][:1] == ["string"] else \
                LUA_NAMES.get((a["types"] or ["any"])[0], "value")
            nm = names[i - 1][0] if i - 1 < len(names) and names[i - 1][0] else fallback
            if a["default"] is not None:
                parts.append(f"{nm}: {typ} = {lua_value(a['default'])}")
            elif a.get("optional"):
                parts.append(f"{nm}?: {typ}")
            else:
                parts.append(f"{nm}: {typ}")
        params = ", ".join(parts)
    return f"{table}.{name}({params})", (" &rarr; " + html.escape(rets[0])) if rets else ""


def cpp_param_decls(sig):
    inner = sig[sig.index("(") + 1:end_of_params(sig)]
    out, depth, cur = [], 0, ""
    for ch in inner + ",":
        if ch == "," and depth == 0:
            if cur.strip() and cur.strip() != "...":
                out.append(cur.partition("=")[0])
            cur = ""
            continue
        depth += {"(": 1, "<": 1, "{": 1, ")": -1, ">": -1, "}": -1}.get(ch, 0)
        cur += ch
    return out


def fn_rows(rows):
    """rows = [(section, code, extra_html, comment)] -> html"""
    a, section = [], None
    for sec, code, extra, comment in rows:
        if sec != section:
            if section is not None:
                a.append("</div>")
            section = sec
            if sec:
                a.append(f"<h3>{html.escape(sec)}</h3>")
            a.append("<div class=\"fns\">")
        a.append(f"<div class=\"fn\"><code>{html.escape(code)}{extra}</code>"
                 + (f"<span>{html.escape(comment)}</span>" if comment else "") + "</div>")
    if section is not None:
        a.append("</div>")
    return a


def build():
    api = {}
    for h in sorted(glob.glob(os.path.join(LIBS, "*.h"))):
        api.update(cpp_structs(h))
    api.update(cpp_structs(os.path.join(ROOT, "Engine/Core/Input.h"), {"Input"}))
    log = cpp_structs(os.path.join(ROOT, "Engine/Core/Log.h"), {"Log"})
    api["Log"] = [f for f in log.get("Log", []) if fn_name(f[1]) in ("Info", "Warn", "Error")]
    # Input: only what scripts use (the rest is for the engine's window code)
    api["Input"] = [f for f in api.get("Input", []) if not fn_name(f[1]).startswith(("Set", "Begin", "Release"))]
    quality = []                                          # functions of a namespace, not a struct
    for ln in read(os.path.join(ROOT, "Engine/Project/Quality.h")).split("\n"):
        m = re.match(r"((?:int|void|bool|std::[\w:<>]+)\s+(\w+)\([^;]*\));\s*(?://\s*(.*))?$", ln)
        if m and m.group(2) in ("Points", "SetPoints", "Set", "GetValue", "Names", "Save", "ApplyNow", "DetectPoints", "DetectSummary"):
            quality.append(("", re.sub(r"\s+", " ", m.group(1)), m.group(3) or ""))
    api["Quality"] = quality
    lua = lua_tables()

    parts, missing = [], []
    for group, names in GROUPS:
        for name, desc in names:
            fns = api.get(name, [])
            if not fns and name not in lua:
                missing.append(name)
            if fns:   # C++ page
                a = [f'<article id="code/api-{name.lower()}" data-tab="code" data-lang="cpp" '
                     f'data-group="API: {html.escape(group)}" data-title="{name}">',
                     f"<h1>{name}</h1>", f"<p class=\"lead\">{html.escape(desc)}</p>",
                     f"<p class=\"langs\">C++: <code>{name}::Name(...)</code></p>", EXTRA.get(name, "")]
                a += fn_rows([(sec, sig, "", comment) for sec, sig, comment in fns])
                parts.append("\n".join(x for x in a if x) + "\n</article>")
            if name in lua:   # Lua page
                by_name = {}
                for sec, sig, comment in fns:
                    by_name.setdefault(fn_name(sig), []).append((sec, sig, comment))
                rows, extra_rows = [], []
                for fname, args, rets in lua[name]:
                    cpp = by_name.get(fname, [])
                    code, ret = lua_line(name, fname, args, rets, [c[1] for c in cpp])
                    comment = re.sub(r"\b([A-Z]\w*)::(\w+)", r"\1.\2", next((c[2] for c in cpp if c[2]), LUA_COMMENTS.get((name, fname), "")))   # C++ -> Lua spelling
                    (rows if cpp else extra_rows).append(((cpp[0][0] if cpp else "More"), code, ret, comment))
                order = []
                for r in rows:
                    if r[0] not in order:
                        order.append(r[0])
                rows.sort(key=lambda r: order.index(r[0]))
                a = [f'<article id="code/lua-{name.lower()}" data-tab="code" data-lang="lua" '
                     f'data-group="API: {html.escape(group)}" data-title="{name}">',
                     f"<h1>{name}</h1>", f"<p class=\"lead\">{html.escape(LUA_DESC.get(name, desc))}</p>",
                     f"<p class=\"langs\">Lua: <code>{name}.Name(...)</code></p>", LUA_EXTRA.get(name, "")]
                a += fn_rows(rows + extra_rows)
                parts.append("\n".join(x for x in a if x) + "\n</article>")
    if missing:
        sys.exit("no functions found for " + ", ".join(missing) + " - did " + LIBS + " move?")
    listed = {n for _, names in GROUPS for n, _ in names}
    for t in sorted(set(lua) - listed):
        print("note: Lua's " + t + " isn't in GROUPS, so it has no page", file=sys.stderr)
    return "\n".join(parts)


def main():
    page = read(PAGE)
    begin, end = "<!-- API:BEGIN -->", "<!-- API:END -->"
    if begin not in page or end not in page:
        sys.exit("docs/index.html has no " + begin + " / " + end + " markers")
    head, rest = page.split(begin, 1)
    _, tail = rest.split(end, 1)
    body = build()
    with open(PAGE, "w", encoding="utf-8", newline="\n") as f:
        f.write(head + begin + "\n" + body + "\n" + end + tail)
    print("Updated the API pages in docs/index.html (%d pages)" % body.count("<article"))


if __name__ == "__main__":
    main()
