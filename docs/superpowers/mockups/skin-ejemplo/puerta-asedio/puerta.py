"""puerta.py: writes the picture of the castle's gate for the example skin's lever window, 4 pixels a dp.

    asedio-puerta-cerrada.png   the gate with its doors closed
    asedio-puerta-abierta.png   the same view with them open, and the courtyard behind

They are not drawn: the middle one of the front gates of the game's Valley of Loren (the doors are monster 277, and the
arch and the walls are Client/assets/Data/world31 and object31's) goes to puerta.cpp, which this script compiles, and it
traces the light over it from where a player stands. The textures are made four times finer first.

    puerta.py [folder]          the folder is the skin's when there is none

It needs numpy, scipy, Pillow and g++, and takes some minutes.
"""

import importlib.util
import struct
import subprocess
import sys
import tempfile
from pathlib import Path
from types import SimpleNamespace

import numpy as np
from PIL import Image
from scipy import ndimage

REPO = Path(__file__).resolve().parents[5]
SKIN = REPO / "Client/assets/Interface/skins/ejemplo"
MONSTERS = REPO / "Client/assets/Data/Monster"


def sibling(path: Path):
    spec = importlib.util.spec_from_file_location(path.stem.replace("-", "_"), path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


siege = sibling(REPO / "docs/superpowers/mockups/skin-ejemplo/mapa-asedio/mapa-asedio.py")
from mutools.core.formats.model_format import ModelFormat  # noqa: E402

WIDTH, HEIGHT = 172 * 4, 109 * 4
SAMPLES = 256
# The middle one of the first wall's gates: its place, and what of the world is taken around it, in cells.
GATE_X, GATE_Y, GROUND = 94, 114, 225
# The doors are a little narrower than the arch, and from the front the light would pass at their sides. DOORS_ASIDE is
# how far their model's middle is from its origin.
DOORS, DOORS_ASIDE = 1.06, 50.7
AROUND = (76, 92, 112, 172)
# The eye, and the frame that the picture fills, in the world's units: its left, right, bottom, top and depth.
WIDE = 1000
CAMERA = (GATE_X * 100, GATE_Y * 100 - 1700, 415,
          GATE_X * 100 - WIDE / 2, GATE_X * 100 + WIDE / 2, 203, 203 + WIDE * HEIGHT / WIDTH, GATE_Y * 100 - 20)
FINER = 4
CLOSED, OPEN = 0, 1
DARKEST, DARK, SKY_GLOW = (13, 14, 17), (22, 23, 27), (0.013, 0.012, 0.012)
EXPOSURE, WHITE = 1.35, 1.8
# The well's round corners, inventario-pozo.png's, in pixels.
CORNER = 12
# How deep the drawing of a texture is, in the world's units, and how much it shines: the metals', and the stone's.
METALS = {"gate": (5.0, 0.3), "gatefront": (4.5, 0.3), "castlegate03": (2.0, 0.12)}
STONE = (1.6, 0.03)
# The flags of the wall, which the game leaves black until a guild has the castle.
FLAG = 12


def finer(picture: Image.Image) -> np.ndarray:
    """The texture with FINER times its pixels: smooth, and with its edges as sharp as the small one had them."""
    small = np.asarray(picture.convert("RGBA")).astype("f4") / 255
    around = 4
    wrapped = np.pad(small, ((around, around), (around, around), (0, 0)), mode="wrap")
    height, width = wrapped.shape[:2]
    size = width * FINER, height * FINER
    big = np.stack([Image.fromarray(wrapped[..., channel]).resize(size, Image.LANCZOS) for channel in range(4)], -1)
    least = ndimage.minimum_filter(wrapped, (3, 3, 1)).repeat(FINER, 0).repeat(FINER, 1)
    most = ndimage.maximum_filter(wrapped, (3, 3, 1)).repeat(FINER, 0).repeat(FINER, 1)
    soft = ndimage.gaussian_filter(big, (FINER * 0.8, FINER * 0.8, 0))
    big = np.clip(big + (big - soft) * 0.6, least, most)
    edge = around * FINER
    return (np.clip(big[edge:-edge, edge:-edge], 0, 1) * 255 + 0.5).astype(np.uint8)


def posed(path: Path, action: int = 0):
    """The model's meshes at the first key of an action: texture name, points, normals and uvs of its triangles."""
    model = ModelFormat().decode(path.read_bytes(), SimpleNamespace(name=path.name, encoding=None))
    before, bones = 24 * sum(each.keys for each in model.actions[:action]), []
    for bone in model.bones:
        place, around = np.zeros(3), np.eye(3)
        if not bone.dummy:
            place = np.frombuffer(bone.keys, "<f4", 3, before).astype(float)
            angles = np.frombuffer(bone.keys, "<f4", 3, before + 12 * model.actions[action].keys)
            around = siege.turn(*angles.astype(float))
            if bone.parent >= 0:
                parent_turn, parent_place = bones[bone.parent]
                place, around = parent_turn @ place + parent_place, parent_turn @ around
        bones.append((around, place))
    for mesh in model.meshes:
        name = mesh.texture_name.split(b"\0")[0].decode("latin1").lower()
        # The client adds the light of an _R mesh to what is behind.
        if name.rpartition(".")[0].endswith("_r"):
            continue
        points = np.frombuffer(mesh.vertices, np.dtype([("bone", "<i4"), ("at", "<f4", 3)]))
        normals = np.frombuffer(mesh.normals, np.dtype([("bone", "<i4"), ("to", "<f4", 3), ("point", "<i4")]))
        uvs = np.frombuffer(mesh.uvs, "<f4").reshape(-1, 2)
        corners = []
        for triangle in np.frombuffer(mesh.triangles, np.uint8).reshape(-1, 64):
            numbers = np.frombuffer(triangle[2:26].tobytes(), "<i2").reshape(3, 4)
            corners += [numbers[:, [0, 1, 2]]] + ([numbers[:, [0, 2, 3]]] if triangle[0] == 4 else [])
        point, normal, uv = np.moveaxis(np.array(corners), 1, 0)
        placed = np.array([bones[bone & 0xFFFF][0] @ at + bones[bone & 0xFFFF][1] for bone, at in points])
        turned = np.array([bones[bone & 0xFFFF][0] @ to for bone, to, _ in normals])
        yield name, placed[point], turned[normal], uvs[uv]


class Scene:
    """What puerta.cpp reads: the textures and the triangles in the world's places."""

    def __init__(self) -> None:
        self.textures: list[tuple[np.ndarray, float, float]] = []
        self.triangles: list[np.ndarray] = []
        self._numbers: dict[Path, int] = {}
        self._models: dict[tuple[Path, int], list] = {}
        self._folders = {folder: {path.name.lower(): path for path in folder.iterdir()}
                         for folder in (siege.OBJECTS, MONSTERS)}

    def texture(self, folder: Path, name: str) -> int:
        stem, _, extension = name.rpartition(".")
        endings = ("ozj", "ozt") if extension.startswith("j") else ("ozt", "ozj")
        files = self._folders[folder]
        path = next(files[f"{stem}.{ending}"] for ending in endings if f"{stem}.{ending}" in files)
        if path not in self._numbers:
            self._numbers[path] = len(self.textures)
            picture = siege.ozj(path) if path.suffix.lower() == ".ozj" else siege.ozt(path)
            self.textures.append((finer(picture), *METALS.get(stem, STONE)))
        return self._numbers[path]

    def put(self, path: Path, at: tuple, angles: tuple = (0, 0, 0), scale: float = 1, action: int = 0) -> None:
        if (path, action) not in self._models:
            self._models[path, action] = [(self.texture(path.parent, name), *shape)
                                          for name, *shape in posed(path, action)]
        around = siege.turn(*angles)
        for texture, points, normals, uvs in self._models[path, action]:
            self.add(texture, points @ around.T * scale + at, normals @ around.T, uvs)

    def add(self, texture: int, points: np.ndarray, normals: np.ndarray, uvs: np.ndarray) -> None:
        rows = np.empty((len(points), 25), "<f4")
        rows[:, 0] = texture
        rows[:, 1:] = np.concatenate([points, normals, uvs], 2).reshape(-1, 24)
        self.triangles.append(rows)

    def write(self, path: Path, camera: tuple) -> None:
        with path.open("wb") as file:
            file.write(struct.pack("<2i8f", len(self.textures), sum(map(len, self.triangles)), *camera))
            for texels, relief, shine in self.textures:
                file.write(struct.pack("<2i2f", texels.shape[1], texels.shape[0], relief, shine) + texels.tobytes())
            for rows in self.triangles:
                file.write(rows.tobytes())


def objects():
    data = siege.opened((siege.WORLD / "EncTerrain31.obj").read_bytes())
    for index in range(struct.unpack_from("<h", data, 2)[0]):
        kind, x, y, z, *angles, scale = struct.unpack_from("<h7f", data, 4 + 30 * index)
        path = siege.OBJECTS / f"Object{kind + 1:02d}.bmd"
        left, low, right, high = AROUND
        if (path.exists() and kind not in siege.UNSEEN | siege.NOT_IN_THE_SIEGE | {FLAG}
                and left <= x / 100 <= right and low <= y / 100 <= high):
            yield path, (x, y, z), np.radians(angles), scale


def put_ground(scene: Scene) -> None:
    """The two layers of the ground in one texture, and a square of the world's heights for each cell."""
    every, texels = siege.CELLS**2, 32
    data = siege.opened((siege.WORLD / "EncTerrain31.map").read_bytes())
    lower, upper, alpha = (siege.grid(data, np.uint8, 2 + layer * every) for layer in range(3))
    raw = (siege.WORLD / "TerrainHeight.OZB").read_bytes()
    heights = siege.grid(raw, np.uint8, len(raw) - every) * 1.5
    tiles = {number: siege.ozj(siege.WORLD / f"{name}.OZJ").convert("RGB") for number, name in enumerate(siege.TILES)}
    left, low, right, high = AROUND
    rows, columns = np.mgrid[low * texels:high * texels, left * texels:right * texels]

    def layer(numbers: np.ndarray) -> np.ndarray:
        shown = numbers[rows // texels, columns // texels]
        out = np.zeros((*rows.shape, 3), "f4")
        for number in np.unique(shown):
            tile = tiles.get(int(number), tiles[2])
            small = np.asarray(tile.resize((tile.width * texels // 64, tile.height * texels // 64), Image.BOX))
            here = shown == number
            out[here] = small[rows[here] % small.shape[0], columns[here] % small.shape[1]]
        return out

    share = ndimage.map_coordinates(alpha / 255, [rows / texels, columns / texels], order=1)[..., None]
    share = share * (upper[rows // texels, columns // texels] != 255)[..., None]
    picture = np.full((*rows.shape, 4), 255, np.uint8)
    picture[..., :3] = np.clip(layer(lower) * (1 - share) + layer(upper) * share, 0, 255)
    y, x = np.mgrid[low:high, left:right]
    halves = np.array([[(0, 0), (1, 0), (1, 1)], [(0, 0), (1, 1), (0, 1)]])
    corners = (halves + np.stack([x, y], -1).reshape(-1, 1, 1, 2)).reshape(-1, 3, 2)
    slope_y, slope_x = np.gradient(heights / 100)
    at = corners[..., 1], corners[..., 0]
    normals = np.stack([-slope_x[at], -slope_y[at], np.ones(at[0].shape)], -1)
    points = np.concatenate([corners * 100.0, heights[at][..., None]], -1)
    uvs = (corners - (left, low)) / (right - left, high - low)
    scene.textures.append((picture, *STONE))
    scene.add(len(scene.textures) - 1, points, normals, uvs)


def smooth(values: np.ndarray, start: float, end: float) -> np.ndarray:
    share = np.clip((values - start) / (end - start), 0, 1)
    return share * share * (3 - 2 * share)


def graded(picture: np.ndarray) -> np.ndarray:
    """The traced light as the skin shows it: a dark sky and stone almost gray, with gold where the sun is."""
    light, covered = picture[..., :3].astype(float), picture[..., 3:].astype(float)
    height, width = light.shape[:2]
    y, x = (np.mgrid[0:height, 0:width] + 0.5) / height
    aside = x - width / height / 2
    glow = np.exp(-(aside / 0.55) ** 2 - ((y - 0.42) / 0.34) ** 2)[..., None]
    sky = np.array(DARKEST) + (np.array(DARK) - DARKEST) * smooth(y, 0, 0.6)[..., None]
    light = light + (1 - covered) * ((sky / 255) ** 2.2 + glow * SKY_GLOW)
    light *= 1 - 0.65 * smooth(np.abs(aside), 0.36, 0.8)[..., None]
    light += sum(ndimage.gaussian_filter(np.clip(light - 0.5, 0, 2), (size * height, size * height, 0)) * 0.10
                 for size in (0.012, 0.045))
    gray = light @ np.array([0.3, 0.59, 0.11])
    light = light + (gray[..., None] - light) * 0.18
    bright = smooth(gray, 0.02, 0.5)[..., None]
    light = light * (np.array([0.96, 1.0, 1.03]) * (1 - bright) + np.array([1.07, 1.0, 0.86]) * bright)
    # A film's curve: soft at both ends.
    light = light * EXPOSURE
    light = light ** 1.12 * (1 + light / WHITE**2) / (1 + light)
    shown = np.clip(light, 0, 1) ** (1 / 2.2)
    shade, inside = well(height, width)
    return np.concatenate([shown * shade, inside], -1)


def well(height: int, width: int) -> tuple[np.ndarray, np.ndarray]:
    """The shade that the edge of the well throws on what is in it, most from above, and its round corners."""
    y, x = np.mgrid[0:height, 0:width] + 0.5
    out_x = np.abs(x - width / 2) - width / 2 + CORNER
    out_y = np.abs(y - height / 2) - height / 2 + CORNER
    deep = CORNER - np.hypot(np.maximum(out_x, 0), np.maximum(out_y, 0)) - np.minimum(np.maximum(out_x, out_y), 0)
    shade = (0.35 + 0.65 * smooth(deep, 0, 16)) * (0.75 + 0.25 * smooth(y, 0, 40))
    return shade[..., None], np.clip(deep + 0.5, 0, 1)[..., None]


def gate(action: int) -> Scene:
    out = Scene()
    for path, at, angles, scale in objects():
        out.put(path, at, angles, scale)
    middle = (GATE_X * 100 - DOORS_ASIDE * DOORS, GATE_Y * 100 + 50, GROUND)
    out.put(MONSTERS / "Monster74.bmd", middle, scale=DOORS, action=action)
    put_ground(out)
    return out


def main() -> None:
    folder = Path(sys.argv[1]) if len(sys.argv) > 1 else SKIN
    with tempfile.TemporaryDirectory() as work:
        program, drawn, picture = (Path(work) / name for name in ("puerta", "scene", "picture"))
        source = Path(__file__).with_name("puerta.cpp")
        subprocess.run(["g++", "-O3", "-march=native", "-std=c++20", "-pthread", source, "-o", program], check=True)
        for action, name in ((CLOSED, "cerrada"), (OPEN, "abierta")):
            gate(action).write(drawn, CAMERA)
            subprocess.run([program, drawn, picture, str(WIDTH), str(HEIGHT), str(SAMPLES)], check=True)
            pixels = graded(np.fromfile(picture, "<f4").reshape(HEIGHT, WIDTH, 4))
            out = Image.fromarray((pixels * 255 + 0.5).astype(np.uint8))
            out.save(folder / f"asedio-puerta-{name}.png", optimize=True)


if __name__ == "__main__":
    main()
