"""Edits reaper-menu.ini for menu.sh: menu.py <reaper-menu.ini> <menu.txt> <ids> [--write]
Adds what is missing, takes out what menu.txt says to, and leaves everything else as the user has it. Prints what changes."""
import re, sys

def read(path):
    """A list of [name, lines]. The first has no name."""
    parts = [[None, []]]
    for line in open(path, encoding="utf-8", newline="").read().splitlines():
        m = re.match(r"\[(.*)\]$", line)
        if m: parts.append([m[1], []])
        else: parts[-1][1].append(line)
    return parts

def unpack(lines):
    """Items as [text, icon], and the other lines."""
    items, icons, rest = {}, {}, []
    for l in lines:
        m = re.match(r"(item|icon)_(\d+)=(.*)$", l)
        if m: (items if m[1] == "item" else icons)[int(m[2])] = m[3]
        elif l: rest.append(l)
    return [[items[n], icons.get(n)] for n in sorted(items)], rest

def pack(items, rest):
    return rest + [f"icon_{n}={i[1]}" for n, i in enumerate(items) if i[1]] + [f"item_{n}={i[0]}" for n, i in enumerate(items)] + [""]

def fill(items, wanted, unwanted, icon):
    """items with what is missing added at the end. wanted: [id, name] or None for a separator."""
    said, out = [], []
    for i in items:
        if i[0].split(" ")[0] in unwanted: said.append("- " + i[0].split(" ", 1)[-1])
        else: out.append(i)
    have = {i[0].split(" ")[0] for i in out}
    gap = bool(out) # also a line between what was there and what is new
    for w in wanted:
        if w is None: gap = bool(out)
        elif w[0] not in have:
            if gap and not out[-1][0].startswith("-1"): out.append(["-1", None])
            out.append([f"{w[0]} {w[1]}", icon]); said.append("+ " + w[1])
            gap = False
    return out, said

def edit(parts, plan):
    said = []
    def section(name):
        for p in parts:
            if p[0] == name: return p
        parts.append([name, []]); return parts[-1]
    menu, toolbars, unwanted = plan
    p = section("Main extensions")
    items, rest = unpack(p[1])
    if not items: sys.exit("The Extensions menu has never been changed. In Options > Customize menus/toolbars, add a submenu called User to Main extensions, and run this again.")
    start = next((n for n, i in enumerate(items) if i[0] == "-2 User"), None)
    if start is None: start = len(items); items += [["-2 User", None], ["-3", None]]
    depth, end = 0, start
    while True: # to the end of this submenu, past any inside it
        depth += {"-2": 1, "-3": -1}.get(items[end][0].split(" ")[0], 0)
        if depth == 0: break
        end += 1
    inside, s = fill(items[start + 1:end], menu, unwanted, None)
    p[1] = pack(items[:start + 1] + inside + items[end:], rest)
    said += ["User menu: " + x for x in s]
    for name, title, wanted in toolbars:
        p = section(name)
        items, rest = unpack(p[1])
        items, s = fill(items, wanted, unwanted, "text_wide_tt")
        if not any(l.startswith("title=") for l in rest): rest.append("title=" + title); s.append("called " + title)
        p[1] = pack(items, rest)
        said += [name + ": " + x for x in s]
    return said

def plan(listing, ids):
    known = {}
    for l in open(ids, encoding="utf-8"):
        f = l.split()
        if len(f) == 3: known[f[0], f[1]] = f[2]
    menu, main, midi, unwanted = [], [], [], set()
    for l in open(listing, encoding="utf-8"):
        l = l.strip()
        if l == "---":
            for x in (menu, main, midi): x.append(None)
        elif l.startswith("- "): unwanted |= {known.get((l[2:], s)) for s in ("0", "32060")}
        elif l and not l.startswith("#"):
            script, long, short, where = [x.strip() for x in (l + " ").split("|")]
            one = script if script.startswith("_") else known.get((script, "0"), "MISSING")
            if one == "MISSING": sys.exit(script + " isn't installed. Run install.sh first.")
            menu.append([one, long]); main.append([one, short])
            if where == "midi": midi.append([known[script, "32060"], short])
    return menu, [["Floating toolbar 2", "User", main], ["Floating MIDI toolbar 1", "User MIDI", midi]], unwanted

if __name__ == "__main__":
    path, listing, ids = sys.argv[1:4]
    parts = read(path)
    said = edit(parts, plan(listing, ids))
    print("\n".join(said))
    if said and "--write" in sys.argv:
        open(path, "w", encoding="utf-8", newline="").write("\n".join(l for name, lines in parts for l in (["[%s]" % name] if name else []) + lines).rstrip("\n") + "\n")
