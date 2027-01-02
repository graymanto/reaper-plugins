"""Checks tests/tools/menu.py: python3 tests/menu_test.py"""
import os, sys, tempfile
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "tools"))
import menu

START = "[Main extensions]\ndefault=1\nitem_0=-2 SWS\nitem_1=_A a\nitem_2=-3\nitem_3=-2 User\nitem_4=_MINE My own\nitem_5=_OLD Old one\nitem_6=-2 Inside\nitem_7=_B b\nitem_8=-3\nitem_9=-3\nitem_10=_C c\n\n[Floating toolbar 1]\nicon_0=x\nitem_0=_D d\n"
PLAN = ([["_N1", "New 1"], None, ["_N2", "New 2"]], [["Floating toolbar 2", "User", [["_N1", "One"]]]], {"_OLD", None})
with tempfile.TemporaryDirectory() as d:
    path = os.path.join(d, "m.ini")
    def load(text): open(path, "w").write(text); return menu.read(path)
    def text(parts): return "\n".join(l for n, ls in parts for l in (["[%s]" % n] if n else []) + ls)
    parts = load(START)
    menu.edit(parts, PLAN)
    items = [i[0] for i in menu.unpack(parts[1][1])[0]]
    assert items == ["-2 SWS", "_A a", "-3", "-2 User", "_MINE My own", "-2 Inside", "_B b", "-3", "-1", "_N1 New 1", "-1", "_N2 New 2", "-3", "_C c"], items
    assert "icon_0=x" in text(parts) and "title=User" in text(parts) and "default=1" in text(parts)
    again = load(text(parts))
    assert menu.edit(again, PLAN) == [] and text(again).split() == text(parts).split(), "a second run changes nothing"
    moved = load(text(parts).replace("New 2", "Renamed"))
    assert menu.edit(moved, PLAN) == [] and "Renamed" in text(moved), "a name the user changed stays"
    bare = load("[Main extensions]\nitem_0=_A a\n")
    menu.edit(bare, PLAN)
    assert [i[0] for i in menu.unpack(bare[1][1])[0]] == ["_A a", "-2 User", "_N1 New 1", "-1", "_N2 New 2", "-3"]
print("menu: all passed")
