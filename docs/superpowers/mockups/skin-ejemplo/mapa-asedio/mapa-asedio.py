"""mapa-asedio.py: writes the example skin's maps of the siege, the game's Valley of Loren seen from straight above.

    asedio-mapa.png        512 x 512, the whole map for the minimap from afar
    asedio-mapa-cerca.png  1024 x 1024, the same for the minimap from near
    asedio-plano.png       640 x 660, the castle for the Senior's window, with the crop and stretch of senatusmap.jpg

They are not drawn: the game's ground, objects and textures (Client/assets/Data/world31 and object31) go to vista.cpp,
which this script compiles, and it draws them in the game's own places. A cell (x, y) of the world is at (x, 256 - y) of
the map, as in the game's Map1.jpg, so the minimap's dots and orders fall where they did. What the player never sees,
outside the walls, is filled with the game's rocks and fades into the panel. The walls, the gates and the light of each
entrance are marked over it, at the places Map1.jpg marks them.

It needs numpy, scipy, Pillow and g++, and takes some seconds.
"""

import io
import struct
import subprocess
import sys
import tempfile
from pathlib import Path
from types import SimpleNamespace

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

REPO = Path(__file__).resolve().parents[5]
SKIN = REPO / "Client/assets/Interface/skins/ejemplo"
WORLD = REPO / "Client/assets/Data/world31"
OBJECTS = REPO / "Client/assets/Data/object31"
sys.path.insert(0, str(REPO / "Client/tools/mutools/src"))

from mutools.core.formats.model_format import ModelFormat  # noqa: E402

CELLS = 256
DRAWN = 4096
FINE = 2048
SCALE = FINE // CELLS
PANEL = (13, 14, 17)
TILES = ("TileGrass01", "TileGrass02", "TileGround01", "TileGround02", "TileGround03", "TileWater01", "TileWood01",
         *(f"TileRock0{number}" for number in range(1, 8)))
# The boxes that only give out smoke, fire or light, and the light meshes: from above they are not seen.
UNSEEN = {0, 11, 31, 35, 42, 52, 53, 54, 65, 66, 70, 77}
# What the siege takes away (0x42b480), and its burnt wood, which would be noise at this size.
NOT_IN_THE_SIEGE = {16, 38, 39, 40, 50, 58, 59, 78, 80, 81, 82, 83, 84, 85, 41, 67, 68, 69}
HUGE_ROCK, ROCK = 27, 1
# Each wall: its row of cells, its ends and its gates (the objects of type 10).
WALLS = ((114.4, 51.5, 135.0, (68, 94, 120)), (161.4, 65.5, 124.5, (82, 108)), (204.4, 79.0, 110.5, (94,)))
GOLD, VIOLET, BLUE = (1, 0.78, 0.30), (0.78, 0.45, 1), (0.42, 0.75, 1)
# The entrances that Map1.jpg lights: cell, direction in degrees, length, spread, color and strength.
LIGHTS = ((26.8, 42.6, 0, 19, 5.6, GOLD, 0.95), (141.6, 103.8, 223, 19, 5.6, GOLD, 0.95),
          (165, 43.4, 180, 19, 5.6, VIOLET, 0.95), (160.2, 203.8, 0, 15, 4.6, GOLD, 0.8),
          (94, 243.5, -90, 25, 8, BLUE, 0.9))
# senatusmap.jpg over Map1.jpg, matched by their pixels (correlation 0.98): the corner and the size of what the Senior's
# window shows of it, in cells.
PLAN_BOX = (36.197, 13.666, 36.197 + 160 * 0.75401, 13.666 + 165 * 0.85137)


def opened(data: bytes) -> bytes:
    """The world files' cipher."""
    key = bytes.fromhex("D17352F6D29ACB273EAF593137B3E7A2")
    out, last = bytearray(len(data)), 0x5E
    for index, byte in enumerate(data):
        out[index] = ((byte ^ key[index % 16]) - last) & 0xFF
        last = (byte + 0x3D) & 0xFF
    return bytes(out)


def ozj(path: Path) -> Image.Image:
    return Image.open(io.BytesIO(path.read_bytes()[24:])).convert("RGBA")


def ozt(path: Path) -> Image.Image:
    data = path.read_bytes()
    width, height = struct.unpack_from("<hh", data, 16)
    rows = np.frombuffer(data, np.uint8, width * height * 4, 22).reshape(height, width, 4)
    return Image.fromarray(rows[::-1][..., [2, 1, 0, 3]].copy())


def grid(data: bytes, kind: type, offset: int) -> np.ndarray:
    return np.frombuffer(data, kind, CELLS * CELLS, offset).reshape(CELLS, CELLS)


def turn(x: float, y: float, z: float) -> np.ndarray:
    (sx, sy, sz), (cx, cy, cz) = np.sin((x, y, z)), np.cos((x, y, z))
    around_x = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]])
    around_y = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
    around_z = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]])
    return around_z @ around_y @ around_x


class Art:
    """The textures of the scene, by name, and the models as (texture, points, normals, uvs) at their first pose."""

    def __init__(self) -> None:
        self.textures = [ozj(WORLD / f"{name}.OZJ") for name in TILES]
        self._files = {path.name.lower(): path for path in OBJECTS.iterdir()}
        self._numbers: dict[str, int] = {}
        self._models: dict[int, list] = {}

    def _texture(self, name: str) -> int:
        if name not in self._numbers:
            stem, _, extension = name.rpartition(".")
            jpeg, targa = self._files.get(f"{stem}.ozj"), self._files.get(f"{stem}.ozt")
            first, second = (jpeg, targa) if extension.startswith("j") else (targa, jpeg)
            path = first or second
            if path is None:
                raise FileNotFoundError(name)
            self._numbers[name] = len(self.textures)
            self.textures.append(ozj(path) if path.suffix.lower() == ".ozj" else ozt(path))
        return self._numbers[name]

    def model(self, kind: int) -> list:
        if kind not in self._models:
            path = OBJECTS / f"Object{kind + 1:02d}.bmd"
            hidden = kind in UNSEEN or kind in NOT_IN_THE_SIEGE or not path.exists()
            self._models[kind] = [] if hidden else list(self._meshes(path))
        return self._models[kind]

    def _meshes(self, path: Path):
        model = ModelFormat().decode(path.read_bytes(), SimpleNamespace(name=path.name, encoding=None))
        keys, bones = model.actions[0].keys, []
        for bone in model.bones:
            if bone.dummy:
                bones.append((np.eye(3), np.zeros(3)))
                continue
            place = np.frombuffer(bone.keys, "<f4", 3, 0).astype(float)
            around = turn(*np.frombuffer(bone.keys, "<f4", 3, 12 * keys).astype(float))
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
                corners.append(numbers[:, [0, 1, 2]])
                if triangle[0] == 4:
                    corners.append(numbers[:, [0, 2, 3]])
            point, normal, uv = np.moveaxis(np.array(corners), 1, 0)
            placed = np.array([bones[bone & 0xFFFF][0] @ at + bones[bone & 0xFFFF][1] for bone, at in points])
            turned = np.array([bones[bone & 0xFFFF][0] @ to for bone, to, _ in normals])
            yield self._texture(name), placed[point], turned[normal], uvs[uv]


def placed(art: Art, kind: int, at: tuple, angles: tuple, scale: float) -> list[np.ndarray]:
    around, out = turn(*angles), []
    for texture, points, normals, uvs in art.model(kind):
        rows = np.empty((len(points), 25), "<f4")
        rows[:, 0] = texture
        rows[:, 1:] = np.concatenate([points @ around.T * scale + at, normals @ around.T, uvs], 2).reshape(-1, 24)
        out.append(rows)
    return out


def far_from_the_field() -> np.ndarray:
    """How many cells each quarter of a cell is away from where a player can stand, walls included."""
    attributes = bytes(byte ^ b"\xfc\xcf\xab"[index % 3]
                       for index, byte in enumerate(opened((WORLD / "EncTerrain31.att").read_bytes())))
    blocked, empty = 0x04, 0x08
    free = (grid(attributes, "<u2", 4) & (blocked | empty)) == 0
    # The last rows and columns are free and lead nowhere.
    free[247:], free[:, 249:] = False, False
    areas, _ = ndimage.label(free)
    field = np.isin(areas, [areas[100, 100], areas[205, 166]])
    around = 12
    closed = ndimage.binary_closing(np.pad(field, around, mode="edge"), iterations=9)[around:-around, around:-around]
    walls = 2.3
    inside = ndimage.distance_transform_edt(~ndimage.binary_fill_holes(closed | field)) < walls
    return ndimage.distance_transform_edt(~np.kron(inside, np.ones((4, 4), bool))) / 4


def mountains(art: Art, away: np.ndarray) -> list[np.ndarray]:
    """The game's rocks sown outside the walls: small beside them, and big and in heaps farther."""
    chance = np.random.default_rng(30)
    heaps = ndimage.zoom(chance.random((20, 20)), CELLS / 20, order=3)
    step, farthest, out = 2.9, 46, []
    for row in np.arange(-2, CELLS + 2, step):
        for column in np.arange(-2, CELLS + 2, step):
            x, y = column + chance.uniform(-1.4, 1.4), row + chance.uniform(-1.4, 1.4)
            ix, iy = (int(np.clip(value * 4, 0, CELLS * 4 - 1)) for value in (x, y))
            distance = away[iy, ix]
            if not 1 <= distance <= farthest:
                continue
            scale = chance.uniform(2.3, 4.4) * (1 if distance > 5 else 0.42 + 0.1 * distance)
            height = 60 + min(distance, 9) * 22 + heaps[iy // 4, ix // 4] * 900 * min(1, distance / 12)
            lean = np.radians(12)
            angles = (chance.uniform(-lean, lean), chance.uniform(-lean, lean), chance.uniform(0, 2 * np.pi))
            kind = HUGE_ROCK if chance.random() < 0.8 else ROCK
            out += placed(art, kind, (x * 100, y * 100, height), angles, scale)
    return out


def write_scene(path: Path, away: np.ndarray) -> None:
    art, triangles = Art(), []
    objects = opened((WORLD / "EncTerrain31.obj").read_bytes())
    for index in range(struct.unpack_from("<h", objects, 2)[0]):
        kind, x, y, z, *angles, scale = struct.unpack_from("<h7f", objects, 4 + 30 * index)
        triangles += placed(art, kind, (x, y, z), np.radians(angles), scale)
    triangles += mountains(art, away)
    ground = opened((WORLD / "EncTerrain31.map").read_bytes())
    heights = (WORLD / "TerrainHeight.OZB").read_bytes()
    light = np.asarray(ozj(WORLD / "TerrainLight.OZJ").convert("RGB")) / 255
    every = CELLS * CELLS
    with path.open("wb") as file:
        file.write(struct.pack("<2i", len(art.textures), sum(map(len, triangles))))
        for texture in art.textures:
            file.write(struct.pack("<2i", *texture.size) + texture.tobytes())
        for rows in triangles:
            file.write(rows.tobytes())
        file.write(ground[2 : 2 + 2 * every])
        for values in (grid(ground, np.uint8, 2 + 2 * every) / 255,
                       grid(heights, np.uint8, len(heights) - every) * 1.5, light):
            file.write(values.astype("<f4").tobytes())


def from_above(away: np.ndarray) -> np.ndarray:
    with tempfile.TemporaryDirectory() as folder:
        program, scene, picture = (Path(folder) / name for name in ("vista", "scene", "picture"))
        source = Path(__file__).with_name("vista.cpp")
        subprocess.run(["g++", "-O3", "-std=c++20", "-pthread", source, "-o", program], check=True)
        write_scene(scene, away)
        subprocess.run([program, scene, picture, str(DRAWN)], check=True)
        drawn = np.fromfile(picture, np.uint8).reshape(DRAWN, DRAWN, 3)
    return np.asarray(Image.fromarray(drawn).resize((FINE, FINE), Image.BOX)).astype("f4") / 255


def blurred(gray: np.ndarray, cells: float) -> np.ndarray:
    return ndimage.gaussian_filter(gray, cells * SCALE)


def colored(picture: np.ndarray, away: np.ndarray, north: np.ndarray) -> np.ndarray:
    """The castle in light stone with its paths lighter, the field in dull earth, the rocks in cold gray."""
    gray = picture @ np.array([0.3, 0.59, 0.11], "f4")
    paths = np.clip(blurred(gray, 0.55) - blurred(blurred(gray, 0.55), 5), -0.05, 0.09)
    stone = (gray * (1 + paths * 2.2))[..., None] * np.array([0.93, 0.90, 0.85])
    earth = picture * 0.55 + gray[..., None] * np.array([1.1, 1.0, 0.82]) * 0.45
    castle = np.clip((north - 113) / 3, 0, 1)[..., None]
    inside = castle * (picture * 0.42 + stone * 0.55) + (1 - castle) * earth
    water = np.clip((picture[..., 2:] - picture[..., :1]) * 6, 0, 1)
    inside = inside * (1 - water) + picture * water
    rocks = (gray * 0.45 + blurred(gray, 0.3) * 0.55)[..., None] * np.array([0.93, 0.96, 1.02])
    outside = np.clip((away - 0.2) / 2, 0, 1)[..., None]
    uneven = ndimage.zoom(np.random.default_rng(4).random((24, 24)), FINE / 24, order=3)[:FINE, :FINE] - 0.5
    fade = np.clip((away + uneven * 16 - 13) / 28, 0, 1)
    fade = (fade * fade * (3 - 2 * fade))[..., None]
    return (inside * (1 - outside) + rocks * outside) * (1 - fade) + np.array(PANEL) / 255 * fade


def marked(picture: np.ndarray) -> np.ndarray:
    """The walls, a light line in a dark one, and the gates, dark in a gold edge."""
    layer = Image.new("RGBA", (FINE, FINE))
    draw = ImageDraw.Draw(layer)

    def box(left: float, right: float, row: float, half: float, **look) -> None:
        draw.rounded_rectangle([value * SCALE for value in (left, CELLS - row - half, right, CELLS - row + half)], **look)

    for row, left, right, _ in WALLS:
        box(left, right, row, 1.15, fill=(10, 11, 13, 235))
        box(left + 0.2, right - 0.2, row, 0.55, fill=(214, 204, 184, 255))
    for row, _, _, gates in WALLS:
        for gate in gates:
            box(gate - 2.1, gate + 2.1, row, 1.75, radius=4, fill=(12, 12, 14, 255), outline=(226, 178, 92, 255), width=3)
    over = np.asarray(layer).astype("f4") / 255
    return picture * (1 - over[..., 3:]) + over[..., :3] * over[..., 3:]


def lit(picture: np.ndarray, east: np.ndarray, north: np.ndarray) -> np.ndarray:
    for x, y, degrees, length, spread, color, strength in LIGHTS:
        angle, dx, dy = np.radians(degrees), east - x, north - y
        along, across = dx * np.cos(angle) + dy * np.sin(angle), dy * np.cos(angle) - dx * np.sin(angle)
        wide = np.maximum(spread * (0.3 + along / length), 0.05) * 0.62
        beam = np.clip(1 - along / length, 0, 1) ** 1.3 * np.exp(-((across / wide) ** 2)) * np.clip(along / 0.6 + 1, 0, 1)
        glow = np.clip((beam + 0.8 * np.exp(-(dx**2 + dy**2) / 2.2)) * strength, 0, 1)
        picture = 1 - (1 - picture) * (1 - glow[..., None] * np.array(color))
    return picture


def main() -> None:
    away = far_from_the_field()
    rows, columns = (np.mgrid[0:FINE, 0:FINE] + 0.5) / SCALE
    fine_away = np.asarray(Image.fromarray(away[::-1].astype("f4")).resize((FINE, FINE), Image.BILINEAR))
    picture = lit(marked(colored(from_above(away), fine_away, CELLS - rows)), columns, CELLS - rows)
    whole = Image.fromarray((np.clip(picture, 0, 1) * 255 + 0.5).astype(np.uint8))
    whole.resize((512, 512), Image.LANCZOS).save(SKIN / "asedio-mapa.png", optimize=True)
    whole.resize((1024, 1024), Image.LANCZOS).save(SKIN / "asedio-mapa-cerca.png", optimize=True)
    plan = whole.resize((640, 660), Image.LANCZOS, box=tuple(value * SCALE for value in PLAN_BOX))
    plan.save(SKIN / "asedio-plano.png", optimize=True)


if __name__ == "__main__":
    main()
