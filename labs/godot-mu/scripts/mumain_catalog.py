"""The MuMain interface catalog (throwaway, on the spike branch): pictures of every window sven-n/MuMain's own client
draws, for Emanuel to compare with ours.

The client is MuMain built from its own repository with ENABLE_CONTROL_SOCKET, logged in to OpenMU's test server
(demo mode, as MuMain's in-game tests run it). This script drives it through the control socket
(MuMain docs/control-socket.md): login, select-char, hotkey, click-ui, hover-ui, slot-pixel, console ($win, $preview, $dialog) and
screenshot, and writes <number>-<theme>-<name>.png with names.txt (file TAB caption) into the output folder.

    mumain_catalog.py <socket path> <output folder> <theme> [first picture number]
"""
import json
import os
import socket
import sys
import threading
import time
from pathlib import Path

import numpy
from PIL import Image

WIDTH, HEIGHT = 1024, 768  # the window the workflow opens
ACCOUNT, PASSWORD, CHARACTER = 'testgm2', 'testgm2', 'testgm2Sum'  # level 400 Dimension Master, all 12 slots worn

HOTKEYS = [
    ('c', 'personaje', 'Personaje (C)'),
    ('i', 'inventario', 'Inventario (I)'),
    ('p', 'grupo', 'Grupo (P)'),
    ('t', 'misiones', 'Misiones (T)'),
    ('g', 'guild', 'Guild (G)'),
    ('f', 'amigos', 'Amigos (F)'),
    ('u', 'menu-ventanas', 'Menú de ventanas (U)'),
    ('d', 'comandos', 'Comandos (D)'),
    ('f1', 'ayuda', 'Ayuda (F1)'),
    ('j', 'comandos-chat', 'Comandos del chat (J)'),
    ('m', 'mover', 'Mover de mapa (M)'),
    ('a', 'nivel-maestro', 'Árbol de nivel maestro (A)'),
    ('b', 'gens', 'Gens (B)'),
    ('z', 'mu-helper', 'MU Helper (Z)'),
]

WINDOWS = ('guard luckycoin coinexchange npcquest storage storageext npcshop mix trade inventoryext myshop '
           'purchaseshop luckyitem ingameshop senatus gateman gateswitch catapult crywolf siege guildinfo duelwatch '
           'gensranking market goldbowman lena masterlevel doppel kanturu temple empire bloodcastle devilsquare '
           'charinfo party pet quest muhelper option help bctime cctime soccer duel kanturuinfo empiretimer '
           'doppelframe duelusers').split()

PREVIEWS = ('bloodcastle chaoscastle temple templeresult duelusers duelwatch crywolf crywolfresult siege igs status '
            'bcresult ccresult dsrank switchbox guildwar kanturu notices').split()


class Control:
    """One connection to the control socket: newline-delimited JSON, one answer per request."""

    def __init__(self, path):
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.sock.connect(path)
        self.file = self.sock.makefile('rwb')
        self.next_id = 0

    def send(self, cmd, timeout=60, **fields):
        self.next_id += 1
        request = {'cmd': cmd, 'id': self.next_id, **fields}
        self.sock.settimeout(timeout)
        self.file.write((json.dumps(request) + '\n').encode())
        self.file.flush()
        line = self.file.readline()
        if not line:
            raise ConnectionError('the client closed the control socket')
        answer = json.loads(line)
        shown = {k: v for k, v in request.items() if k not in ('id', 'password')}
        print(f'  {json.dumps(shown, ensure_ascii=False)} -> {json.dumps(answer, ensure_ascii=False)[:300]}', flush=True)
        return answer


def connect(path, seconds=120):
    deadline = time.time() + seconds
    while time.time() < deadline:
        if os.path.exists(path):
            try:
                control = Control(path)
                control.send('ping')
                return control
            except OSError:
                pass
        time.sleep(1)
    raise TimeoutError(f'no control socket at {path}')


class Catalog:
    def __init__(self, control, out, theme, number):
        self.control, self.out, self.theme, self.number = control, out, theme, number
        self.names = (out / 'names.txt').open('a', encoding='utf-8')

    def shot(self, name, caption, control=None):
        self.number += 1
        stem = f'{self.number:03d}-{self.theme}-{name}'
        jpg = self.out / 'jpg' / f'{stem}.jpg'
        jpg.parent.mkdir(exist_ok=True)
        answer = (control or self.control).send('screenshot', out=str(jpg), quality=95)
        if not answer.get('ok') or not jpg.exists():
            print(f'picture {stem}: FAILED', flush=True)
            return None
        Image.open(jpg).convert('RGB').save(self.out / f'{stem}.png')
        self.names.write(f'{stem}.png\t{caption} [{self.theme}]\n')
        self.names.flush()
        print(f'picture {stem}.png: {caption}', flush=True)
        return stem

    def key(self, key, wait=1.2):
        self.control.send('hotkey', key=key)
        time.sleep(wait)

    def console(self, text, wait=1.2):
        answer = self.control.send('console', text=text)
        time.sleep(wait)
        return answer

    def scene(self):
        return self.control.send('scene').get('result', {}).get('scene')


def changed_share(out, before, after):
    first = numpy.asarray(Image.open(out / f'{before}.png').convert('L'), dtype=numpy.int16)
    second = numpy.asarray(Image.open(out / f'{after}.png').convert('L'), dtype=numpy.int16)
    share = float((numpy.abs(first - second) > 24).mean())
    print(f'{after}: {share:.1%} changed from {before}', flush=True)
    return share


def create_button_pixel(width, height):
    """The middle of the selection screen's Create button, as MuMain's CharSelMainWin.h lays it out."""
    scale = min(max(min(width / 800, height / 600), 1.0), 2.0)  # UI::Scaling::SceneBarScale
    margin, button_w, button_h = round(22 * scale), round(54 * scale), round(30 * scale)
    top = round(567 / 600 * height) - button_h - round(11 * scale)
    return margin + button_w // 2, top + button_h // 2


def wait_scene(catalog, wanted, seconds):
    deadline = time.time() + seconds
    while time.time() < deadline:
        if catalog.scene() in wanted:
            return True
        time.sleep(1)
    return False


def front_end(catalog, path):
    wait_scene(catalog, ('server_list', 'login'), 120)
    time.sleep(4)
    catalog.shot('servidores', 'Lista de servidores')
    # The login runs on this connection; another one takes a picture a second meanwhile, to catch the account window.
    watcher = Control(path)
    result = {}
    thread = threading.Thread(
        target=lambda: result.update(catalog.control.send('login', timeout=120, account=ACCOUNT, password=PASSWORD)))
    thread.start()
    frames = []
    while thread.is_alive() and len(frames) < 40:
        scene = watcher.send('scene').get('result', {}).get('scene')
        stem = f'login-{len(frames):02d}'
        jpg = catalog.out / 'jpg' / f'{stem}.jpg'
        jpg.parent.mkdir(exist_ok=True)
        if watcher.send('screenshot', out=str(jpg), quality=95).get('ok'):
            frames.append((scene, jpg))
        time.sleep(0.5)
    thread.join()
    print(f'login frames: {[scene for scene, _ in frames]}', flush=True)
    # The scene "login" holds the server choice and then the account window: the last frame before the character
    # list is the account window, the middle one is likelier the server choice.
    login_frames = [jpg for scene, jpg in frames if scene == 'login']
    picks = [('login', login_frames[-1], 'Login (cuenta y contraseña)')] if login_frames else []
    if len(login_frames) > 2:
        picks.append(('login-medio', login_frames[len(login_frames) // 2], 'Login, a mitad de camino'))
    for name, jpg, caption in picks:
        catalog.number += 1
        stem = f'{catalog.number:03d}-{catalog.theme}-{name}'
        Image.open(jpg).convert('RGB').save(catalog.out / f'{stem}.png')
        catalog.names.write(f'{stem}.png\t{caption} [{catalog.theme}]\n')
        print(f'picture {stem}.png: {caption}', flush=True)
    if not result.get('ok'):
        raise RuntimeError(f'login failed: {result}')
    time.sleep(3)
    selection = catalog.shot('seleccion', 'Selección de personaje')
    x, y = create_button_pixel(WIDTH, HEIGHT)
    catalog.control.send('click-ui', x=x, y=y)
    time.sleep(2)
    creation = catalog.shot('crear-personaje', 'Crear personaje')
    # Esc closes the create window; with none open it would ask to leave, so it goes only when the window came up.
    if selection and creation and changed_share(catalog.out, selection, creation) > 0.04:
        catalog.key('esc', 2)
    answer = catalog.control.send('select-char', timeout=120, name=CHARACTER)
    if not answer.get('ok'):
        catalog.key('esc', 2)
        answer = catalog.control.send('select-char', timeout=120, name=CHARACTER)
    if not answer.get('ok'):
        raise RuntimeError(f'select-char failed: {answer}')
    time.sleep(6)


def in_game(catalog):
    catalog.shot('juego', 'En el juego: el HUD solo')
    for key, name, caption in HOTKEYS:
        catalog.key(key)
        catalog.shot(name, caption)
        catalog.key(key, 0.6)
    # Tab toggles the minimap, and while it is up the game takes no other key (HotKey.cpp): Tab again closes it.
    catalog.key('tab')
    catalog.shot('minimapa', 'Minimapa (Tab)')
    catalog.key('tab')
    catalog.key('c')
    catalog.key('i')
    catalog.shot('personaje-e-inventario', 'Personaje e inventario juntos')
    catalog.key('c', 0.6)
    for slot, name, caption in ((0, 'ayuda-arma', 'Inventario: ayuda del arma equipada'),
                                (7, 'ayuda-alas', 'Inventario: ayuda de las alas')):
        pixel = catalog.control.send('slot-pixel', grid='equipment', slot=slot).get('result', {})
        if 'x' not in pixel:
            print(f'no picture {name}: the inventory slot {slot} has no pixel', flush=True)
        else:
            catalog.control.send('hover-ui', x=pixel['x'], y=pixel['y'])
            time.sleep(1.2)
            catalog.shot(name, caption)
    catalog.control.send('hover-ui', x=512, y=200)
    catalog.key('i', 0.8)
    catalog.key('esc')
    catalog.shot('menu', 'Menú del sistema (Esc)')
    catalog.key('esc', 0.8)
    for line in ('hola a todos', 'el chat muestra lo que se habla', 'y guarda las lineas anteriores'):
        catalog.control.send('say', text=line)
        time.sleep(0.8)
    catalog.key('enter', 0.8)
    catalog.control.send('type', text='escribiendo en el chat')
    time.sleep(0.8)
    catalog.shot('chat', 'Chat: escribiendo, con mensajes')
    catalog.key('esc', 0.8)
    for window in WINDOWS:
        catalog.console(f'$win {window}')
        catalog.shot(f'win-{window}', f'$win {window}')
        catalog.console(f'$win {window}', 0.6)
    for event in PREVIEWS:
        catalog.console(f'$preview {event}', 1.8)
        catalog.shot(f'preview-{event}', f'$preview {event} (evento con datos de ejemplo)')
        catalog.console('$preview off', 0.8)
    catalog.console('$dialog')
    catalog.shot('dialogo', 'Diálogo de confirmación ($dialog)')
    catalog.key('esc', 0.8)
    catalog.console('$dialog item 0 0 9')
    catalog.shot('dialogo-objeto', 'Diálogo con un objeto ($dialog item)')
    catalog.key('esc', 0.8)


def main():
    path, out, theme = sys.argv[1], Path(sys.argv[2]), sys.argv[3]
    number = int(sys.argv[4]) if len(sys.argv) > 4 else 0
    out.mkdir(parents=True, exist_ok=True)
    catalog = Catalog(connect(path), out, theme, number)
    try:
        front_end(catalog, path)
        in_game(catalog)
    except (OSError, RuntimeError, ConnectionError) as error:
        print(f'stopped: {error}', flush=True)
    print(f'last number {catalog.number}', flush=True)
    (out / f'last-number-{theme}.txt').write_text(str(catalog.number))


if __name__ == '__main__':
    main()
