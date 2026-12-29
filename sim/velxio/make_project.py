"""Builds a Velxio project from the Wokwi diagram.json.

Usage: make_project.py <diagram.json> <out.vlx|out.zip> [--chips-dir sim/chips]

- The board type is renamed to the Velxio board id.
- The custom chips of sim/chips/ are added with their sources; their
  #include "wokwi-api.h" is replaced by wokwi-compat.h, which maps the Wokwi chip API
  to the Velxio one.
- Parts Velxio does not have are replaced (relay module -> LED) or dropped
  (logic analyzer: Velxio has its own scope).
- .vlx (Velxio project): parts are placed by layout.json, every net is wired as a minimum
  spanning tree between its pins (short chains instead of stars to the board) and all wires are
  auto-routed by Velxio around the parts. Pin positions per part kind come from parts.json.
- .zip (Wokwi format): Wokwi positions and wiring, no routing.
- The firmware is not compiled by Velxio: upload .pio/build/qemu/firmware.merged.bin.
"""

import argparse
import base64
import json
import os
import re
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
BOARD_ID = "esp32-devkit-c-v4"
# Pins of the board that are connected inside the board
BOARD_NETS = {"GND.1": "GND", "GND.2": "GND", "GND.3": "GND"}
COLORS = {
    "red": "#ff0000",
    "black": "#000000",
    "green": "#00c800",
    "blue": "#0000ff",
    "yellow": "#ffff00",
    "orange": "#ff8800",
    "white": "#ffffff",
    "gray": "#808080",
    "purple": "#800080",
    "gold": "#ffd700",
}
BOARD_TYPES = {"board-esp32-devkit-c-v4": "board-velxio-esp32-devkit-c-v4"}
DROP_TYPES = ("wokwi-logic-analyzer",)
SKETCH = (
    "// DPVControl: Velxio does not compile this project.\n"
    "// Upload .pio/build/qemu/firmware.merged.bin via File > Upload firmware.\n"
    "void setup() {}\nvoid loop() {}\n"
)


def chip_source(chips_dir, name, compat):
    with open(os.path.join(chips_dir, name + ".chip.c"), encoding="utf-8") as f:
        src = f.read()
    src, n = re.subn(r'#include\s+"wokwi-api\.h"', lambda _: compat, src, count=1)
    if n != 1:
        raise SystemExit("%s.chip.c does not include wokwi-api.h" % name)
    return src


def convert(diagram, chips_dir, compat, merge_pixels=False):
    parts = []
    renamed_pins = {}
    pixels = [p for p in diagram["parts"] if p["type"] == "wokwi-neopixel"]
    pixel_ids = {p["id"] for p in pixels} if merge_pixels and len(pixels) > 1 else set()
    if pixel_ids:
        # One matrix instead of single pixels: far fewer wires (the chain runs inside it).
        cols = (len(pixels) + 1) // 2
        parts.append(
            {
                "type": "wokwi-neopixel-matrix",
                "id": "ledBar",
                "left": min(p["left"] for p in pixels),
                "top": min(p["top"] for p in pixels),
                "attrs": {"rows": 2, "cols": cols},
            }
        )
    for p in diagram["parts"]:
        t = p["type"]
        if t in DROP_TYPES or p["id"] in pixel_ids:
            continue
        p = dict(p)
        if t in BOARD_TYPES:
            p["type"] = BOARD_TYPES[t]
        elif t == "wokwi-relay-module":
            # Velxio only has a bare relay (coil + contacts); an LED shows the powerbank output.
            p["type"] = "wokwi-led"
            p["attrs"] = {"color": "purple", "label": "Powerbank"}
            renamed_pins[p["id"]] = {"IN": "A", "GND": "C"}
        parts.append(p)

    ids = {p["id"] for p in parts}
    matrix_pins = {"DIN": "DIN", "VDD": "VCC", "VSS": "GND"}
    connections = []
    for c in diagram["connections"]:
        if all(e.partition(":")[0] in pixel_ids for e in c[:2]):
            continue
        ends = []
        for end in c[:2]:
            part, _, pin = end.partition(":")
            if part in pixel_ids:
                part, pin = "ledBar", matrix_pins.get(pin, pin)
            if part.startswith("$"):
                break
            if part not in ids:
                break
            pins = renamed_pins.get(part)
            if pins is not None:
                if pin not in pins:
                    break
                pin = pins[pin]
            ends.append("%s:%s" % (part, pin))
        if len(ends) == 2:
            connections.append([ends[0], ends[1], c[2], c[3] if len(c) > 3 else []])

    chips = {}
    for p in parts:
        if p["type"].startswith("chip-"):
            name = p["type"][len("chip-") :]
            if name not in chips:
                with open(
                    os.path.join(chips_dir, name + ".chip.json"), encoding="utf-8"
                ) as f:
                    chip_json = f.read()
                chips[name] = (chip_source(chips_dir, name, compat), chip_json)

    out = dict(diagram)
    out["parts"] = parts
    out["connections"] = connections
    out.pop("dependencies", None)
    return out, chips


def part_kind(part):
    t = part["type"]
    if t.startswith("chip-"):
        return "chip:" + t[len("chip-") :]
    if t.startswith("board-velxio-"):
        return "board:" + t[len("board-velxio-") :]
    return t[len("wokwi-") :] if t.startswith("wokwi-") else t


def nets_of(connections):
    """Groups the connected pins into nets (union-find)."""
    parent = {}

    def find(a):
        parent.setdefault(a, a)
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a

    colors = {}
    for a, b, color, _ in connections:
        for end in (a, b):
            find(end)
        parent[find(a)] = find(b)
        colors.setdefault(a, color)
        colors.setdefault(b, color)
    for pin in list(parent):
        part, _, name = pin.partition(":")
        if part == "esp" and name in BOARD_NETS:
            parent[find(pin)] = find("esp:" + BOARD_NETS[name])
    nets = {}
    for pin in parent:
        if pin != "esp:GND" or pin in colors:
            nets.setdefault(find(pin), []).append(pin)
    return [sorted(n) for n in nets.values()], colors


def spanning_tree(nodes):
    """Prim's minimum spanning tree with Manhattan distance.

    A node is a list of (pin, (x, y)) alternatives (pins connected inside a part); an edge uses
    the closest pair. Returns (pin_a, pin_b) pairs.
    """

    def dist(a, b):
        return min(
            (abs(pa[1][0] - pb[1][0]) + abs(pa[1][1] - pb[1][1]), pa[0], pb[0])
            for pa in a
            for pb in b
        )

    if len(nodes) < 2:
        return []
    inside = {0}
    edges = []
    while len(inside) < len(nodes):
        best = None
        for i in inside:
            for j in range(len(nodes)):
                if j in inside:
                    continue
                d = dist(nodes[i], nodes[j]) + (j,)
                if best is None or d < best:
                    best = d
        edges.append((best[1], best[2]))
        inside.add(best[3])
    return edges


def build_vlx(project, chips, layout, kinds, name, wasm):
    parts = {p["id"]: p for p in project["parts"]}
    pos = {}
    for pid, p in parts.items():
        x, y = layout.get(pid, (p["left"], p["top"]))
        pos[pid] = (x, y)

    def pin_xy(pin):
        pid, _, pname = pin.partition(":")
        kind = kinds.get(part_kind(parts[pid]))
        if kind is None or pname not in kind["pins"]:
            raise SystemExit(
                "parts.json: no position for %s (%s)" % (pin, part_kind(parts[pid]))
            )
        dx, dy = kind["pins"][pname]
        return pos[pid][0] + dx, pos[pid][1] + dy

    def endpoint(pin):
        pid, _, pname = pin.partition(":")
        x, y = pin_xy(pin)
        return {
            "componentId": BOARD_ID if pid == "esp" else pid,
            "pinName": pname,
            "x": x,
            "y": y,
        }

    nets, colors = nets_of(project["connections"])
    wires = []
    for net in nets:
        nodes = []
        board_gnd = []
        for pin in net:
            if pin == "esp:GND":
                continue
            if pin.startswith("esp:") and pin[4:] in BOARD_NETS:
                board_gnd.append((pin, pin_xy(pin)))
            else:
                nodes.append([(pin, pin_xy(pin))])
        if board_gnd:
            nodes.insert(0, board_gnd)
        for a, b in spanning_tree(nodes):
            color = colors.get(a) or colors.get(b) or "green"
            wires.append(
                {
                    "id": "w%d" % len(wires),
                    "start": endpoint(a),
                    "end": endpoint(b),
                    "waypoints": [],
                    "color": COLORS.get(
                        color, color if color.startswith("#") else "#888888"
                    ),
                    "autoRouted": True,
                }
            )

    board_group = "group-" + BOARD_ID
    file_groups = {board_group: [{"name": "sketch.ino", "content": SKETCH}]}
    components = []
    board = None
    for pid, p in parts.items():
        x, y = pos[pid]
        t = p["type"]
        if t.startswith("board-velxio-"):
            board = {
                "id": BOARD_ID,
                "boardKind": BOARD_ID,
                "x": x,
                "y": y,
                "activeFileGroupId": board_group,
                "languageMode": "arduino",
                "serialBaudRate": 0,
            }
            continue
        props = dict(p.get("attrs") or {})
        if t.startswith("chip-"):
            chip = t[len("chip-") :]
            src, chip_json = chips[chip]
            props = {
                "chipName": chip,
                "sourceC": src,
                "chipJson": chip_json,
                "wasmBase64": wasm.get(chip, ""),
                "layout": "breakout",
            }
            if p.get("attrs"):
                props["attrs"] = dict(p["attrs"])
            file_groups["group-chip-" + pid] = [
                {"name": "chip.c", "content": src},
                {"name": "chip.json", "content": chip_json},
            ]
            meta = "custom-chip"
        else:
            meta = part_kind(p)
        if p.get("rotate"):
            props["rotation"] = p["rotate"]
        components.append(
            {"id": pid, "metadataId": meta, "x": x, "y": y, "properties": props}
        )

    return {
        "format": "velxio-project",
        "version": 1,
        "name": name,
        "boards": [board],
        "fileGroups": file_groups,
        "components": components,
        "wires": wires,
        "activeBoardId": BOARD_ID,
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("diagram")
    ap.add_argument("out")
    ap.add_argument("--chips-dir", default=os.path.join(HERE, "..", "chips"))
    ap.add_argument("--chip-sources", help="also write the converted chip sources here")
    ap.add_argument(
        "--chip-wasm", help="embed the compiled <chip>.chip.wasm files of this folder"
    )
    args = ap.parse_args()

    with open(args.diagram, encoding="utf-8") as f:
        diagram = json.load(f)
    with open(os.path.join(HERE, "wokwi-compat.h"), encoding="utf-8") as f:
        compat = f.read()
    project, chips = convert(
        diagram, args.chips_dir, compat, merge_pixels=args.out.endswith(".vlx")
    )

    if args.chip_sources:
        os.makedirs(args.chip_sources, exist_ok=True)
        for chip, (src, _) in chips.items():
            with open(
                os.path.join(args.chip_sources, chip + ".chip.c"), "w", encoding="utf-8"
            ) as f:
                f.write(src)

    if args.out.endswith(".vlx"):
        with open(os.path.join(HERE, "layout.json"), encoding="utf-8") as f:
            layout = {k: v for k, v in json.load(f).items() if not k.startswith("_")}
        with open(os.path.join(HERE, "parts.json"), encoding="utf-8") as f:
            kinds = json.load(f)
        wasm = {}
        if args.chip_wasm:
            for chip in chips:
                path = os.path.join(args.chip_wasm, chip + ".chip.wasm")
                if os.path.exists(path):
                    with open(path, "rb") as f:
                        wasm[chip] = base64.b64encode(f.read()).decode("ascii")
            missing = sorted(set(chips) - set(wasm))
            if missing:
                raise SystemExit("no compiled chip for: " + ", ".join(missing))
        vlx = build_vlx(project, chips, layout, kinds, "DPVControl", wasm)
        with open(args.out, "w", encoding="utf-8") as f:
            json.dump(vlx, f, indent=1)
        print(
            "%d parts, %d wires, %d chips -> %s"
            % (len(vlx["components"]) + 1, len(vlx["wires"]), len(chips), args.out)
        )
        return

    with zipfile.ZipFile(args.out, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("diagram.json", json.dumps(project, indent=2))
        z.writestr("sketch.ino", SKETCH)
        for name, (src, chip_json) in chips.items():
            z.writestr(name + ".chip.c", src)
            z.writestr(name + ".chip.json", chip_json)
    print(
        "%d parts, %d connections, %d chips -> %s"
        % (len(project["parts"]), len(project["connections"]), len(chips), args.out)
    )


if __name__ == "__main__":
    main()
