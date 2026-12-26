"""Chooses where the creatures stand and writes placements.json, which Placements.cs turns into records.

    find_placements.py find  <work folder>              chooses the spots (sites and numbers: SITES below)
    find_placements.py check <work folder> [plugin.esp] tests placements.json, and the built plugin, against the game files

Everything is derived from the navmeshes of the five official masters. The active plugins of the MO2 profile are only read, to stay clear of
their monsters and of navmesh they changed. The work folder keeps what was read (delete it to read again). Nothing else is written.
"""
import hashlib, heapq, json, math, os, pickle, struct, sys, zlib
from collections import Counter, defaultdict
from multiprocessing import Pool

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, 'placements.json')
MIHAIL = os.path.join(HERE, '../../build/research/mihail_achr.json')
# The MO2 folder, the profile in it, and the game
MO2 = os.environ.get('MO2_ROOT', 'C:/Modding/MO2').rstrip('/\\') + '/'
PROFILE = MO2 + 'profiles/' + os.environ.get('MO2_PROFILE', 'Default') + '/'
GAME = os.environ.get('SKYRIM_ROOT', MO2 + 'Skyrim Special Edition').rstrip('/\\') + '/'
DATA = GAME + 'Data/'
MASTERS = ['skyrim.esm', 'update.esm', 'dawnguard.esm', 'hearthfires.esm', 'dragonborn.esm']
TAMRIEL = ('skyrim.esm', 0x3C)
AMBUSH_FURNITURE = ('dawnguard.esm', 0x00825D)   # DLC1GroundAmbush01; Dragonborn.esm has another one with the same EditorID

STARTS_DEAD, DISABLED, DELETED, PERSISTENT = 0x200, 0x800, 0x20, 0x400
# Navmesh triangles
DELETED_TRIANGLE, OVERLAPPING, WATER, DOOR = 0x8, 0x20, 0x200, 0x400

# ---------------------------------------------------------------------------------------------------------------------------------- the sites
# husks: (Husk, Shadow, Spectre). door: for a group outside, the interior whose entrance they stand before. king/maiden/queen: which cell of the site. motes: alone, away from any Maiden.
def site(name, cells, husks=(0, 0, 0), king=None, spectre=None, maiden=None, queen=None, motes=0, alone=0, why='', door=None):
    return dict(name=name, cells=cells, husks=husks, king=king, spectre=spectre, maiden=maiden, queen=queen, motes=motes, alone=alone, why=why, door=door)

SITES = [
    # The five largest barrows open to everyone, each with a King in its last hall
    site('Forelhost', ['Forelhost01', 'Forelhost02', 'Forelhost03'], (2, 3, 0), king='Forelhost03', why='largest barrow, resets'),
    site('Volskygge', ['Volskygge01', 'Volskygge02'], (3, 2, 0), king='Volskygge02', alone=1, why='large dragon priest barrow, resets'),
    site('Ragnvald', ['Ragnvald01', 'Ragnvald02', 'Ragnvald03'], (2, 2, 0), king='Ragnvald03', alone=1, why='large dragon priest barrow, never resets'),
    site('Valthume', ['Valthume00', 'Valthume01', 'Valthume02'], (2, 2, 0), king='Valthume02', alone=1, why='large dragon priest barrow, never resets'),
    site('HighGateRuins', ['HighGateRuins01', 'HighGateRuins02'], (3, 2, 0), king='HighGateRuins02', why='dragon priest barrow, resets; the King stands before the priest\'s own chamber'),
    # Barrows and crypts with a Spectre in the last room
    site('ShroudHearthBarrow', ['ShroudHearthBarrow01', 'ShroudHearthBarrow02'], (3, 1, 1), spectre='ShroudHearthBarrow02', why='resets'),
    site('ForsakenCave', ['ForsakenCave01', 'ForsakenCave02'], (2, 1, 1), spectre='ForsakenCave02', alone=1, why='resets'),
    site('SilverdriftLair', ['SilverdriftLair01'], (2, 1, 1), spectre='SilverdriftLair01', why='resets'),
    site('Volunruud', ['Volunruud01', 'Volunruud02'], (2, 1, 1), spectre='Volunruud02', why='resets'),
    site('Ansilvund', ['Ansilvund01', 'Ansilvund02'], (2, 1, 1), spectre='Ansilvund02', why='resets'),
    site('IronbindBarrow', ['IronbindBarrow01'], (2, 0, 1), spectre='IronbindBarrow01', why='never resets, so a small group'),
    site('VahloksTomb', ['DLC2VahloksTomb01'], (3, 0, 1), spectre='DLC2VahloksTomb01', why='large tomb on Solstheim, never resets'),
    # The rest
    site('SnowVeilSanctum', ['SnowVeilSanctum02'], (2, 1, 0), why="none of Mihail's; never resets"),
    site('Yngvild', ['Yngvild01', 'Yngvild02'], (2, 1, 0), maiden='Yngvild02', motes=2, why="none of Mihail's; haunted, never resets"),
    site('Angarvunde', ['Angarvunde01', 'Angarvunde02', 'Angarvunde03'], (3, 1, 0), alone=1, why='never resets'),
    site('DeadMensRespite', ['DeadMensRespite01'], (2, 1, 0), alone=1, why='resets'),
    site('Folgunthur', ['Folgunthur01', 'Folgunthur02'], (2, 0, 0), why='never resets, so a small group'),
    site('GeirmundsHall', ['GeirmundsHall01'], (2, 1, 0), why='never resets, so a small group'),
    site('ReachcliffCave', ['ReachcliffCave01'], (2, 0, 0), why='never resets, so a small group'),
    site('ReachwaterRock', ['ReachwaterRock01'], (2, 0, 0), alone=1, why='never resets, so a small group'),
    site('HalldirsCairn', ['HalldirsCairn01'], (2, 0, 0), why='small, resets'),
    site('SoljundsSinkhole', ['SoljundsSinkhole01'], (2, 0, 0), why='draugr under a mine'),
    site('ShriekwindBastion', ['ShriekwindBastion01'], (2, 1, 0), queen='ShriekwindBastion01', motes=3, why='old Nordic ruin held by vampires, resets'),
    site('BloodskalBarrow', ['DLC2BloodskalBarrow01'], (2, 1, 0), why='large barrow on Solstheim, resets'),
    site('RannveigsFast', ['RannveigsFast01'], (2, 0, 0), maiden='RannveigsFast01', motes=2, why='haunted ruin, never resets'),
    site('SkyboundWatch', ['SkyboundPass01'], (2, 0, 0), why='ruined pass, resets'),
    site('WhiteRidgeBarrow', ['DLC2WhiteRidgeBarrow01', 'DLC2WhiteRidgeBarrow02'], (2, 1, 0), alone=1, why='barrow on Solstheim, never resets'),
    site('HagsEnd', ['HagsEnd01'], (2, 0, 0), why='Nordic ruin held by hagravens, resets'),
    site('WolfskullCave', ['WolfskullCave01'], maiden='WolfskullCave01', motes=2, why='called haunted by its neighbours, resets; not the ritual in the second cell'),
    # Outside: groups of Husks before a barrow
    site('IronbindBarrowOutside', ['IronBindBarrowExterior01', 'IronBindBarrowExterior02'], (2, 1, 0), door='IronbindBarrow01', why='before the barrow'),
    site('RagnvaldOutside', ['RagnvaldExterior02', 'RagnvaldExterior03', 'RagnvaldExterior04'], (2, 1, 0), door='Ragnvald01', why='before the barrow'),
    site('HalldirsCairnOutside', ['HalldirsCairnExterior'], (3, 0, 0), door='HalldirsCairn01', why='before the cairn'),
    site('VolskyggeOutside', ['VolskyggeExterior04', 'VolskyggeExterior02', 'VolskyggeExterior03', 'VolskyggeExterior01'], (2, 1, 0), door='Volskygge01', why='before the barrow'),
    # Queens and Maidens outside
    site('ArcwindPoint', ['ArcwindPointExterior03', 'ArcwindPointExterior09', 'ArcwindPointExterior10'], queen=True, motes=3, why='ruined Nordic town in the mountains'),
    site('WaywardPass', ['WaywardPassExterior'], queen=True, motes=3, why='empty foggy pass'),
    site('DeepFolkCrossing', ['DeepFolkCrossingExterior02', 'DeepFolkCrossingExterior01'], queen=True, motes=3, why='remote ruined bridge'),
    site('PinefrostTower', ['PinefrostTowerExterior03', 'PinefrostTowerExterior01', 'PinefrostTowerExterior04', 'PinefrostTowerExterior02'], queen=True, motes=3, why='ruined tower in snowy woods'),
    site('SkybornAltar', ['SkybornAltarExterior01'], maiden=True, motes=2, why='misty wispmother site no other mod uses'),
    site('ReachClearing', ['POIReach19'], maiden=True, motes=2, why='wispmother clearing no other mod uses'),
    site('WindwardRuins', ['WindwardRuinsExterior'], maiden=True, motes=2, why='snowed-in ruin'),
    site('FolgunthurOutside', ['FolgunthurExterior03', 'FolgunthurExterior01', 'FolgunthurExterior04'], maiden=True, motes=3, why='marsh fog around a barrow'),
    site('MovarthsMarsh', ['MovarthsLairExterior02', 'MovarthsLairExterior01'], maiden=True, motes=3, why='marsh fog'),
    site('WidowsWatchRuins', ['WidowsWatchRuinsExterior02', 'WidowsWatchRuinsExterior01'], maiden=True, motes=3, why='ruined watchtower'),
    site('ColdRockPass', ['ColdRockPassExterior02', 'ColdRockPassExterior01'], maiden=True, motes=2, why='mountain pass'),
    site('YorgrimOverlook', ['YorgrimOverlookExterior02', 'YorgrimOverlookExterior03', 'YorgrimOverlookExterior04'], maiden=True, motes=2, why='snowy overlook with a ruin'),
    site('RoadsideRuins', ['RoadsideRuinsExterior'], maiden=True, motes=2, why='ruin in the misty pine forest'),
    site('SouthernRift', ['POIFallForest14', 'POIFallForest27', 'POIFallForest26'], maiden=True, motes=2, why='remote corner of the autumn forest'),
    site('EasternRift', ['FallowstoneCaveExterior02', 'LostProspectMineExterior02'], maiden=True, motes=3, why='remote corner of the autumn forest'),
    site('WitchmistGrove', ['WitchmistGroveExterior'], maiden=True, motes=2, why='steam of the hot springs'),
]
KING_LOADOUTS = ['Greatsword_Cold', 'Battleaxe_Poison', 'Battleaxe_Cold', 'Greatsword_Poison', 'Greatsword_Cold']
# Dealt out in turn, so that the mix is the same everywhere. A Husk's share of bows and shields is that of vanilla draugr.
WEAPONS = ['Sword', 'Greatsword', 'Axe', 'Bow', 'SwordShield', 'Battleaxe', 'Axe', 'Sword', 'Greatsword', 'Bow', 'Battleaxe', 'SwordShield']
ENCHANTED_EVERY = {'Husk': 10, 'Shadow': 4, 'Spectre': 1}

# ------------------------------------------------------------------------------------------------------------------------------- how far apart
FROM_MIHAIL = 600
FROM_ACTOR = 350         # A living vanilla actor
KING_FROM_ACTOR = 500
FROM_BOSS = 600          # Boss or boss chest of the location
KING_FROM_BOSS = 900
FROM_QUEST = 450         # A reference that a quest fills an alias with
FROM_LOAD_DOOR = 900     # On foot as well as in a straight line
FROM_DOOR = 160
FROM_TRAP = 160
FROM_OTHER_MODS = 400    # A living actor of any active plugin
BETWEEN = 700            # Our own, unless they are a pair
PAIR = (250, 450)
BETWEEN_MAIDENS = 5000
MOTES_FROM_MAIDEN = (300, 800)
CLEARANCE = {'Husk': 64, 'Ambush': 96, 'King': 110, 'Maiden': 90, 'Mote': 64}
FLAT = math.cos(math.radians(18))
MOTE_HEIGHT = 40         # Creature Motion or not, a Mote hovers; it settles by itself
NOT_A_FLOOR = 250        # Another floor this close above or below: too narrow, or an error in the navmesh


# ------------------------------------------------------------------------------------------------------------------------------ reading plugins
def u32(data, at=0):
    return struct.unpack_from('<I', data, at)[0]

def subrecords(data):
    out, at, long = [], 0, 0
    while at + 6 <= len(data):
        kind, size = data[at:at + 4].decode('latin1'), struct.unpack_from('<H', data, at + 4)[0]
        at += 6
        if kind == 'XXXX':
            long = u32(data, at); at += size; continue
        if long:
            size, long = long, 0
        out.append((kind, data[at:at + size])); at += size
    return out

class Plugin:
    def __init__(self, path):
        self.bytes = open(path, 'rb').read()
        self.name = os.path.basename(path).lower()
        size = u32(self.bytes, 4)
        self.start = 24 + size
        self.flags = u32(self.bytes, 8)
        self.masters = [d.rstrip(b'\0').decode('latin1').lower() for k, d in subrecords(self.bytes[24:24 + size]) if k == 'MAST']

    def key(self, form):
        index = form >> 24
        return (self.masters[index] if index < len(self.masters) else self.name, form & 0xFFFFFF)

    def walk(self, groups, at=None, end=None, cell=None, world=None, kind=None):
        """(type, flags, key, cell, worldspace, group type or None, data offset, data size)"""
        data = self.bytes
        if at is None:
            at, end = self.start, len(data)
        while at < end:
            if data[at:at + 4] == b'GRUP':
                size, label, group = struct.unpack_from('<III', data, at + 4)
                if group == 0 and data[at + 8:at + 12].decode('latin1') not in groups:
                    at += size; continue
                yield from self.walk(groups, at + 24, at + size, self.key(label) if group in (6, 8, 9) else cell,
                                     self.key(label) if group == 1 else world, group)
                at += size
            else:
                size, flags, form = struct.unpack_from('<III', data, at + 4)
                yield (data[at:at + 4].decode('latin1'), flags, self.key(form), cell, world, kind, at + 24, size)
                at += 24 + size

    def fields(self, record):
        data = self.bytes[record[6]:record[6] + record[7]]
        if record[1] & 0x40000:
            data = zlib.decompress(data[4:])
        return subrecords(data)

def read_navmesh(plugin, data):
    if not data:
        return None
    world = u32(data, 8)
    if world:
        y, x = struct.unpack_from('<hh', data, 12)
        place = (plugin.key(world), x, y)
    else:
        place = (plugin.key(u32(data, 12)),)
    count = u32(data, 16); at = 20
    vertices = [struct.unpack_from('<3f', data, at + 12 * i) for i in range(count)]; at += 12 * count
    count = u32(data, at); at += 4
    triangles = [struct.unpack_from('<3H3hHH', data, at + 16 * i) for i in range(count)]; at += 16 * count
    count = u32(data, at); at += 4
    links = [(plugin.key(u32(data, at + 10 * i + 4)), struct.unpack_from('<H', data, at + 10 * i + 8)[0]) for i in range(count)]
    return dict(place=place, vertices=vertices, triangles=triangles, links=links)

class Official:
    """The five masters; of every record the last official version."""
    GROUPS = {'CELL', 'WRLD', 'LCTN', 'ECZN', 'QUST', 'NPC_', 'LVLN', 'DOOR', 'ACTI', 'LCRT', 'KYWD', 'MSTT'}

    def __init__(self):
        self.plugins = [Plugin(DATA + name) for name in MASTERS]
        self.records, self.home = {}, {}
        self.children, self.kinds = defaultdict(list), defaultdict(list)
        for index, plugin in enumerate(self.plugins):
            for record in plugin.walk(self.GROUPS):
                key = record[2]
                if key not in self.records:
                    self.kinds[record[0]].append(key)
                    self.home[key] = (record[3], record[4])
                    if record[3]:
                        self.children[record[3]].append(key)
                self.records[key] = (index, record)
        self.cache = {}

    def fields(self, key):
        if key not in self.cache:
            index, record = self.records[key]
            found = {}
            for kind, data in self.plugins[index].fields(record):
                found.setdefault(kind, data)
            self.cache[key] = found
        return self.cache[key]

    def all_fields(self, key):
        index, record = self.records[key]
        return self.plugins[index].fields(record)

    def kind(self, key):
        return self.records[key][1][0]

    def flags(self, key):
        return self.records[key][1][1]

    def link(self, key, field, at=0):
        data = self.fields(key).get(field)
        if not data or len(data) < at + 4 or not u32(data, at):
            return None
        return self.plugins[self.records[key][0]].key(u32(data, at))

    def key_in(self, key, form):
        return self.plugins[self.records[key][0]].key(form)

    def name(self, key):
        return self.fields(key).get('EDID', b'').rstrip(b'\0').decode('latin1') if key in self.records else ''

    def position(self, key):
        data = self.fields(key).get('DATA')
        return struct.unpack('<6f', data[:24]) if data and len(data) >= 24 else None

    def navmesh(self, key):
        return read_navmesh(self.plugins[self.records[key][0]], self.fields(key).get('NVNM'))

# --------------------------------------------------------------------------------------------------------------------- the other active plugins
def active_plugins():
    lines = lambda path: [l.rstrip('\r\n') for l in open(path, encoding='utf-8-sig')]
    active = {l[1:].strip().lower() for l in lines(PROFILE + 'plugins.txt') if l.startswith('*')}
    order = [l.strip().lower() for l in lines(PROFILE + 'loadorder.txt') if l.strip() and l[0] != '#']
    always = set(MASTERS) | ({l.strip().lower() for l in lines(GAME + 'Skyrim.ccc')} if os.path.exists(GAME + 'Skyrim.ccc') else set())
    paths = {}
    for root in [DATA] + [MO2 + 'mods/' + l[1:] for l in reversed(lines(PROFILE + 'modlist.txt')) if l[:1] == '+'] + [MO2 + 'overwrite']:
        try:
            for entry in os.scandir(root):
                if entry.name[-4:].lower() in ('.esp', '.esm', '.esl'):
                    paths[entry.name.lower()] = entry.path
        except OSError:
            pass
    order = [n for n in order if (n in active or n in always) and n in paths and n != 'terrorsofthevoid.esp']
    first = lambda n: n.endswith(('.esm', '.esl')) or bool(open(paths[n], 'rb').read(12)[8] & 1)
    order.sort(key=lambda n: not first(n))   # Stable: masters load first
    return [paths[n] for n in order]

def read_other(job):
    path, cells = job
    try:
        plugin = Plugin(path)
        actors, objects, navmeshes = [], [], []
        for record in plugin.walk({'CELL', 'WRLD'}):
            if record[0] == 'NAVM' and record[3] in cells:
                navmeshes.append((record[2], record[1], read_navmesh(plugin, dict(plugin.fields(record)).get('NVNM'))))
            elif record[0] == 'ACHR' or record[0] == 'REFR' and record[3] in cells:
                fields = dict(plugin.fields(record))
                if len(fields.get('DATA', b'')) < 24 or 'NAME' not in fields:
                    continue
                spot = struct.unpack_from('<3f', fields['DATA'])
                place = record[4] or record[3]
                (actors if record[0] == 'ACHR' else objects).append((record[2], record[1], place, spot))
        return plugin.name, actors, objects, navmeshes, None
    except Exception as error:   # An odd plugin must not stop the search, but it is reported
        return os.path.basename(path).lower(), [], [], [], repr(error)

def others(work, cells):
    """What the active plugins put into these cells. The last version of a record wins, as in the game."""
    stamp = hashlib.md5(repr(sorted(cells)).encode()).hexdigest()[:8]
    path = os.path.join(work, f'others_{stamp}.pkl')
    if os.path.exists(path):
        return pickle.load(open(path, 'rb'))
    result = dict(actors={}, objects={}, navmeshes={}, errors=[], plugins=0)
    with Pool(8) as pool:
        for name, actors, objects, navmeshes, error in pool.imap(read_other, [(p, cells) for p in active_plugins()], chunksize=4):
            result['plugins'] += 1
            if error:
                result['errors'].append((name, error))
            for key, flags, place, spot in actors:
                result['actors'][key] = (name, flags, place, spot)
            for key, flags, place, spot in objects:
                if name not in MASTERS:
                    result['objects'][key] = (name, flags, place, spot)
            for key, flags, navmesh in navmeshes:
                result['navmeshes'][key] = (name, flags, navmesh)
    pickle.dump(result, open(path, 'wb'), 4)
    return result

# ------------------------------------------------------------------------------------------------------------------------------ walkable floors
class Floor:
    """All navmesh triangles of an interior, or of the exterior cells around a site, with their neighbours."""
    def __init__(self, navmeshes):
        self.corners, self.flags, self.near, self.edges = [], [], [], []
        first = {}
        for key, mesh in navmeshes.items():
            first[key] = len(self.corners)
            for t in mesh['triangles']:
                self.corners.append(tuple(mesh['vertices'][i] for i in t[:3]))
                self.flags.append(t[6])
        for key, mesh in navmeshes.items():
            for t in mesh['triangles']:
                near, open_edges = [], []
                for side in range(3):
                    value = t[3 + side] & 0xFFFF
                    if t[6] & 1 << side:
                        other, index = mesh['links'][value] if value < len(mesh['links']) else (None, 0)
                        if other in first and index < len(navmeshes[other]['triangles']):
                            near.append(first[other] + index)
                    elif value != 0xFFFF and value < len(mesh['triangles']):
                        near.append(first[key] + value)
                    else:
                        open_edges.append(side)
                self.near.append(near); self.edges.append(open_edges)
        self.centres = [tuple(sum(v[a] for v in c) / 3 for a in range(3)) for c in self.corners]
        self.grid, self.walls = defaultdict(list), defaultdict(list)
        for index, c in enumerate(self.corners):
            if self.flags[index] & DELETED_TRIANGLE:
                continue
            for square in squares(c):
                self.grid[square].append(index)
            for side in self.edges[index]:
                line = (c[side], c[(side + 1) % 3])
                for square in squares(line):
                    self.walls[square].append(line)
        self.part = self.parts()

    def parts(self):
        """Every triangle's connected part, as (part, size)."""
        both = [set(n) for n in self.near]   # A ledge one can only drop from still connects
        for index, near in enumerate(self.near):
            for other in near:
                both[other].add(index)
        self.near = [list(n) for n in both]
        part, self.sizes = [-1] * len(both), []
        for start in range(len(both)):
            if part[start] >= 0:
                continue
            part[start] = len(self.sizes); stack, area = [start], 0
            while stack:
                index = stack.pop(); area += self.area(index)
                for other in both[index]:
                    if part[other] < 0:
                        part[other] = part[start]; stack.append(other)
            self.sizes.append(area)
        return part

    def area(self, index):
        a, b, c = self.corners[index]
        return abs((b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])) / 2

    def main(self):
        return max(range(len(self.sizes)), key=lambda p: self.sizes[p])

    def slope(self, index):
        a, b, c = self.corners[index]
        u, v = [b[i] - a[i] for i in range(3)], [c[i] - a[i] for i in range(3)]
        n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
        length = math.hypot(*n)
        return abs(n[2]) / length if length else 0

    def under(self, x, y):
        """(triangle, height) of every floor at x, y"""
        found = []
        for index in self.grid.get((int(x // 512), int(y // 512)), ()):
            a, b, c = self.corners[index]
            d = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
            if not d:
                continue
            u = ((b[1] - c[1]) * (x - c[0]) + (c[0] - b[0]) * (y - c[1])) / d
            v = ((c[1] - a[1]) * (x - c[0]) + (a[0] - c[0]) * (y - c[1])) / d
            if u >= -1e-4 and v >= -1e-4 and u + v <= 1.0001:
                found.append((index, u * a[2] + v * b[2] + (1 - u - v) * c[2]))
        return found

    def nearest(self, spot, part=None):
        found = [f for f in self.under(spot[0], spot[1]) if part is None or self.part[f[0]] == part]
        if found:
            best = min(found, key=lambda f: abs(f[1] - spot[2]))
            if abs(best[1] - spot[2]) < 200:
                return best[0]
        pool = [i for i in range(len(self.centres)) if part is None or self.part[i] == part]
        return min(pool, key=lambda i: math.dist(self.centres[i], spot))

    def clearance(self, x, y, z):
        """Distance to the nearest edge of the walkable floor, at most 512."""
        best = 512.0
        for i in (-1, 0, 1):
            for j in (-1, 0, 1):
                for a, b in self.walls.get((int(x // 512) + i, int(y // 512) + j), ()):
                    if min(abs(a[2] - z), abs(b[2] - z)) < 150:
                        best = min(best, to_line(x, y, a, b))
        return best

    def distances(self, sources):
        """On foot from the sources: (distance, triangle before this one)"""
        distance, before = {s: 0.0 for s in sources}, {}
        queue = [(0.0, s) for s in sources]
        while queue:
            d, index = heapq.heappop(queue)
            if d > distance[index]:
                continue
            for other in self.near[index]:
                if self.flags[other] & DELETED_TRIANGLE:
                    continue
                new = d + math.dist(self.centres[index], self.centres[other])
                if new < distance.get(other, 1e18):
                    distance[other] = new; before[other] = index
                    heapq.heappush(queue, (new, other))
        return distance, before

    def spots(self, part, clearance, allowed=lambda x, y: True):
        """Points well inside flat floor, no two in the same 96 units."""
        taken, out = set(), []
        for index in range(len(self.corners)):
            if self.part[index] != part or self.flags[index] & (DELETED_TRIANGLE | WATER | DOOR | OVERLAPPING) or self.slope(index) < FLAT:
                continue
            for x, y, z in inner_points(self.corners[index]):
                square = (int(x // 96), int(y // 96), int(z // 96))
                if square in taken or not allowed(x, y):
                    continue
                if any(o != index and 1 < abs(h - z) < NOT_A_FLOOR for o, h in self.under(x, y)):
                    continue
                room = self.clearance(x, y, z)
                if room >= clearance:
                    taken.add(square); out.append((index, (x, y, z), room))
        return out

def squares(points):
    xs, ys = [p[0] for p in points], [p[1] for p in points]
    return [(i, j) for i in range(int(min(xs) // 512), int(max(xs) // 512) + 1) for j in range(int(min(ys) // 512), int(max(ys) // 512) + 1)]

def inside(spot, a, b, c):
    sides = [(q[0] - p[0]) * (spot[1] - p[1]) - (q[1] - p[1]) * (spot[0] - p[0]) for p, q in ((a, b), (b, c), (c, a))]
    return min(sides) >= -1 or max(sides) <= 1

def to_line(x, y, a, b):
    dx, dy = b[0] - a[0], b[1] - a[1]
    size = dx * dx + dy * dy
    t = max(0, min(1, ((x - a[0]) * dx + (y - a[1]) * dy) / size)) if size else 0
    return math.hypot(x - a[0] - t * dx, y - a[1] - t * dy)

def inner_points(corners):
    stack = [corners]
    while stack:
        a, b, c = stack.pop()
        yield tuple((a[i] + b[i] + c[i]) / 3 for i in range(3))
        sides = [(math.dist(a, b), a, b, c), (math.dist(b, c), b, c, a), (math.dist(c, a), c, a, b)]
        length, p, q, r = max(sides)
        if length > 300:
            middle = tuple((p[i] + q[i]) / 2 for i in range(3))
            stack += [(p, middle, r), (middle, q, r)]

# ------------------------------------------------------------------------------------------------------------------------------- the land outside
def land_height(official, cells, x, y):
    cell = cells.get((int(x // 4096), int(y // 4096)))
    land = next((k for k in official.children.get(cell, ()) if official.kind(k) == 'LAND'), None) if cell else None
    data = official.fields(land).get('VHGT') if land else None
    if not data:
        return None
    if land not in official.cache.setdefault('heights', {}):
        steps, rows, start = struct.unpack_from('<1089b', data, 4), [], struct.unpack_from('<f', data)[0]
        for r in range(33):
            start += steps[33 * r]; value = start; row = [value * 8]
            for c in range(1, 33):
                value += steps[33 * r + c]; row.append(value * 8)
            rows.append(row)
        official.cache['heights'][land] = rows
    rows = official.cache['heights'][land]
    fx, fy = x % 4096 / 128, y % 4096 / 128
    c, r = min(int(fx), 31), min(int(fy), 31); fx -= c; fy -= r
    return (rows[r][c] * (1 - fx) + rows[r][c + 1] * fx) * (1 - fy) + (rows[r + 1][c] * (1 - fx) + rows[r + 1][c + 1] * fx) * fy

# ----------------------------------------------------------------------------------------------------------------------- what is in the places
class Search:
    def __init__(self, work):
        self.official = o = Official()
        self.by_name, self.grid = {}, {}
        for key in o.kinds['CELL']:
            name = o.name(key)
            if name:
                self.by_name.setdefault(name.lower(), key)
            if o.home[key][1] == TAMRIEL and len(o.fields(key).get('XCLC', b'')) >= 8 and not o.flags(key) & PERSISTENT:
                self.grid[struct.unpack_from('<ii', o.fields(key)['XCLC'])] = key
        self.persistent_cell = next(k for k in o.kinds['CELL'] if o.home[k][1] == TAMRIEL and o.flags(k) & PERSISTENT)
        self.interior_navmesh, self.outside_navmesh = defaultdict(list), defaultdict(list)
        for key in o.kinds['NAVM']:
            (self.outside_navmesh if o.home[key][1] else self.interior_navmesh)[o.home[key][0]].append(key)
        self.quest = set()
        for quest in o.kinds['QUST']:
            for kind, data in o.all_fields(quest):
                if kind == 'ALFR' and u32(data):
                    self.quest.add(o.key_in(quest, u32(data)))
        self.boss = set()
        for place in o.kinds['LCTN']:
            for kind, data in o.all_fields(place):
                if kind in ('LCSR', 'ACSR'):
                    for at in range(0, len(data) - 15, 16):
                        if o.name(o.key_in(place, u32(data, at))) in ('Boss', 'BossContainer'):
                            self.boss.add(o.key_in(place, u32(data, at + 4)))
        self.outside_refs = defaultdict(list)
        for key in o.children[self.persistent_cell]:
            spot = o.position(key)
            if spot:
                self.outside_refs[int(spot[0] // 4096), int(spot[1] // 4096)].append(key)
        self.places, self.meshes = {}, {}
        interest = set()
        for s in SITES:
            for name in s['cells']:
                key = self.by_name[name.lower()]
                interest.add(key)
                if o.home[key][1]:
                    x, y = self.square(key)
                    interest |= {self.grid[x + i, y + j] for i in (-1, 0, 1) for j in (-1, 0, 1) if (x + i, y + j) in self.grid}
        self.interest = frozenset(interest)
        self.others = others(work, self.interest)
        self.other_actors = defaultdict(list)
        for key, (name, flags, place, spot) in self.others['actors'].items():
            if name not in MASTERS and not flags & (STARTS_DEAD | DISABLED | DELETED):
                self.other_actors[place].append((spot, name))
        self.mihail = defaultdict(list)
        for ref in json.load(open(MIHAIL)):
            if not ref['startsDead']:
                plugin, form = ref['cell'].split('|')
                self.mihail[TAMRIEL if ref['worldspace'] == 'Tamriel' else (plugin.lower(), int(form, 16))].append(ref['pos'])

    def square(self, cell):
        return struct.unpack_from('<ii', self.official.fields(cell)['XCLC'])

    def is_outside(self, cell):
        return bool(self.official.home[cell][1])

    def place(self, cell):
        """Floor, dangers and landmarks of an interior cell, or of the 5x5 exterior cells around one."""
        if cell in self.places:
            return self.places[cell]
        o, outside = self.official, self.is_outside(cell)
        if outside:
            x, y = self.square(cell)
            cells = [self.grid[x + i, y + j] for i in range(-2, 3) for j in range(-2, 3) if (x + i, y + j) in self.grid]
            keys = [k for c in cells for k in self.outside_navmesh[c]]
            refs = [k for c in cells for k in o.children[c]] + [k for i in range(-2, 3) for j in range(-2, 3) for k in self.outside_refs[x + i, y + j]]
        else:
            keys, refs = self.interior_navmesh[cell], o.children[cell]
        p = dict(outside=outside, key=TAMRIEL if outside else cell, load_doors=[], doors=[], traps=[], actors=[], boss=[], quest=[], water=[])
        p['floor'] = Floor({k: m for k, m in ((k, o.navmesh(k)) for k in keys if not o.flags(k) & DELETED) if m})
        now = {k: m for k, m in ((k, o.navmesh(k)) for k in keys) if m}
        changed = {}
        for key, (name, flags, mesh) in self.others['navmeshes'].items():
            if mesh and (key in now or mesh['place'] == (cell,)) and name not in MASTERS:
                changed[key] = name; now[key] = mesh
            if flags & DELETED and key in now:
                changed[key] = name; del now[key]
        p['changed'] = sorted(set(changed.values()))
        p['now'] = Floor(now) if changed else None
        for key in refs:
            kind, flags = o.kind(key), o.flags(key)
            if kind not in ('REFR', 'ACHR') or flags & DELETED:
                continue
            spot = o.position(key)
            if not spot:
                continue
            spot = spot[:3]
            if key in self.boss:
                p['boss'].append((spot, key))
            if key in self.quest:
                p['quest'].append((spot, key))
            if kind == 'ACHR':
                if not flags & (STARTS_DEAD | DISABLED):
                    p['actors'].append((spot, key))
                continue
            base = o.link(key, 'NAME')
            base_kind = o.kind(base) if base in o.records else ''
            if base_kind == 'DOOR':
                (p['load_doors'] if 'XTEL' in o.fields(key) else p['doors']).append((spot, key))
            elif base_kind == 'ACTI' and 'WNAM' in o.fields(base):
                scale = struct.unpack('<f', o.fields(key)['XSCL'])[0] if 'XSCL' in o.fields(key) else 1
                p['water'].append((spot, max(abs(v) for v in struct.unpack_from('<2h', o.fields(base)['OBND']) + struct.unpack_from('<2h', o.fields(base)['OBND'], 6)) * scale))
            elif base_kind in ('ACTI', 'MSTT') and any(w in o.name(base).lower() for w in ('trap', 'pressure', 'tripwire', 'plate')):
                p['traps'].append((spot, key))
        self.places[cell] = p
        return p

    def ways_in(self, cells):
        """For the interior cells of a site, the door a visitor first comes through, by the shortest way on foot from the main entrance."""
        o, best, queue = self.official, {}, []
        outer = []
        for cell in cells:
            for spot, key in self.place(cell)['load_doors']:
                there = o.link(key, 'XTEL')
                if there in o.home and o.home[there][1]:
                    marker, world = self.marker(cell)
                    far = math.dist(o.position(there)[:2], marker[:2]) if marker and world == o.home[there][1] else 0
                    outer.append((cells.index(cell), far, key, cell, spot))
        if not outer:
            return {}
        # The door outside that is nearest to the map marker; others are ways out at the end
        _, _, _, cell, spot = min(outer)
        queue = [(0.0, cell, spot)]
        while queue:
            walked, cell, spot = heapq.heappop(queue)
            if cell in best:
                continue
            best[cell] = spot
            p = self.place(cell); floor, main = p['floor'], p['floor'].main()
            distance, _ = floor.distances([floor.nearest(spot, main)])
            onward = {}
            for door, key in p['load_doors']:
                there = o.link(key, 'XTEL')
                if there in o.home and o.home[there][0] in cells and o.home[there][0] not in best:
                    far = distance.get(floor.nearest(door, main), 0)
                    # Of two doors to the same cell the nearer one is the barred way back from the end
                    onward[o.home[there][0]] = max(onward.get(o.home[there][0], (0, None)), (far, o.position(there)[:3]))
            for target, (far, spot) in onward.items():
                if spot:
                    heapq.heappush(queue, (walked + far, target, spot))
        return best

    def marker(self, cell):
        """(position, worldspace) of the map marker of the cell's location"""
        location = self.official.link(cell, 'XLCN')
        ref = self.official.link(location, 'MNAM') if location else None
        return (self.official.position(ref), self.official.home[ref][1]) if ref and ref in self.official.records else (None, None)

    def water(self, cell):
        """Height of an exterior cell's water. Interiors have placed water only: their own height is left at 0 by the editor and means nothing."""
        height = self.official.fields(cell).get('XCLW')
        height = struct.unpack('<f', height)[0] if height else 1e9
        return height if abs(height) < 1e8 else struct.unpack_from('<ff', self.official.fields(TAMRIEL)['DNAM'])[1]

    def reach(self, spot, enough=25):
        """How many exterior cells one can walk to from here, on the official navmeshes; stops at `enough`."""
        o, meshes, cells, seen = self.official, self.meshes, set(), set()
        def mesh(key):
            if key not in meshes:
                meshes[key] = o.navmesh(key) if key in o.records else None
            return meshes[key]
        x, y = int(spot[0] // 4096), int(spot[1] // 4096)
        keys = [k for i in (-1, 0, 1) for j in (-1, 0, 1) if (x + i, y + j) in self.grid for k in self.outside_navmesh[self.grid[x + i, y + j]]]
        found = {k: m for k, m in ((k, mesh(k)) for k in keys) if m}
        start = None
        for key, m in found.items():
            for index, t in enumerate(m['triangles']):
                a, b, c = (m['vertices'][i] for i in t[:3])
                if inside(spot, a, b, c) and abs((a[2] + b[2] + c[2]) / 3 - spot[2]) < 200:
                    start = (key, index)
        stack = [start] if start else []
        while stack and len(cells) < enough:
            key, index = stack.pop()
            if (key, index) in seen:
                continue
            seen.add((key, index)); m = mesh(key); t = m['triangles'][index]
            cells.add(m['place'])
            for side in range(3):
                value = t[3 + side] & 0xFFFF
                if t[6] & 1 << side:
                    if value < len(m['links']) and mesh(m['links'][value][0]):
                        stack.append(m['links'][value])
                elif value != 0xFFFF:
                    stack.append((key, value))
        return len(cells)

    def problems(self, cell, spot):
        """Why a creature must not stand here: used to choose and, on its own, to check the result."""
        p, found = self.place(cell), []
        def near(points, limit, what):
            closest = min((math.dist(q[0], spot) for q in points), default=1e9)
            if closest < limit:
                found.append(f'{what} at {closest:.0f}')
        near([(m, 0) for m in self.mihail[p['key']]], FROM_MIHAIL, "Mihail's monster")
        near(self.other_actors[p['key']], FROM_OTHER_MODS, "another mod's actor")
        near(p['actors'], FROM_ACTOR, 'vanilla actor')
        near(p['boss'], FROM_BOSS, 'boss or boss chest')
        near(p['quest'], FROM_QUEST, 'quest reference')
        near(p['load_doors'], FROM_LOAD_DOOR, 'load door')
        near(p['doors'], FROM_DOOR, 'door')
        near(p['traps'], FROM_TRAP, 'trap')
        for (x, y, z), half in p['water']:
            if abs(x - spot[0]) < half + 64 and abs(y - spot[1]) < half + 64 and -400 < spot[2] - z < 16:
                found.append(f'water at {z:.0f}')
        if p['outside']:
            here = self.grid.get((int(spot[0] // 4096), int(spot[1] // 4096)))
            if here and spot[2] < self.water(here) + 24:
                found.append(f'water at {self.water(here):.0f}')
            land = land_height(self.official, self.grid, *spot[:2])
            if land is None or abs(land - spot[2]) > 24:
                found.append(f'land at {land}')
        if p['now']:
            floors = [f for f in p['now'].under(*spot[:2]) if abs(f[1] - spot[2]) < 40]
            if not floors or all(p['now'].flags[f[0]] & (WATER | DELETED_TRIANGLE) for f in floors):
                found.append('no floor in the navmesh of ' + ', '.join(p['changed']))
        if 'objects' not in p:
            p['objects'] = [(q, k) for k, (_, f, w, q) in self.others['objects'].items() if w == p['key'] and not f & (DISABLED | DELETED)]
        near(p['objects'], 90, "another mod's object")
        return found

# ----------------------------------------------------------------------------------------------------------------------------------- choosing
class Chooser:
    def __init__(self, search):
        self.search, self.placed, self.notes = search, [], []
        self.counts, self.candidates = Counter(), {}

    def spots(self, cell):
        """Every usable spot of a cell with its distance on foot from where visitors come in, nearest first."""
        if cell in self.candidates:
            return self.candidates[cell]
        s, p = self.search, self.search.place(cell)
        floor, main = p['floor'], p['floor'].main()
        if p['outside']:
            x, y = s.square(cell)
            allowed = lambda a, b: x * 4096 + 64 < a < x * 4096 + 4032 and y * 4096 + 64 < b < y * 4096 + 4032
            # The part of the navmesh that this cell mostly lies on, if one can walk far on it: a mountainside is cut off within so small a map
            here = Counter()
            for index, centre in enumerate(floor.centres):
                if allowed(*centre[:2]):
                    here[floor.part[index]] += floor.area(index)
            for part, _ in here.most_common(3):
                tried = floor.spots(part, min(CLEARANCE.values()), allowed)
                if tried and s.reach(tried[0][1]) >= 25:
                    main = part; break
            else:
                self.candidates[cell] = []   # Only islands
                return []
            marker, _ = s.marker(cell)
            door = min(((math.dist(q, self.centre(cell)), q) for q, _ in p['load_doors']), default=(9e9, None))
            start = self.door or door[1] if self.door or door[0] < 4096 else marker[:3] if marker and math.dist(marker[:2], self.centre(cell)[:2]) < 6000 else None
        else:
            allowed = lambda a, b: True
            start = self.ways.get(cell)
        p['start'] = start
        distance, before = floor.distances([floor.nearest(start, main)]) if start else ({}, {})
        out = []
        for index, spot, room in floor.spots(main, min(CLEARANCE.values()), allowed):
            walk = distance.get(index, 0.0)
            if not p['outside'] and walk < FROM_LOAD_DOOR or s.problems(cell, spot):
                continue
            out.append(dict(spot=spot, room=room, walk=walk, index=index))
        out.sort(key=lambda c: c['walk'])
        p['before'], p['far'] = before, max(distance.values(), default=1.0)
        self.candidates[cell] = out
        return out

    def barrow_door(self, cells, interior):
        """The outside door that leads into this interior, the one nearest to the map marker when it has several."""
        s, o, found = self.search, self.search.official, []
        for cell in cells if interior else ():
            marker, _ = s.marker(cells[0])
            for spot, key in s.place(cell)['load_doors']:
                there = o.link(key, 'XTEL')
                if there in o.home and o.home[there][0] == s.by_name[interior.lower()]:
                    found.append((math.dist(spot[:2], marker[:2]) if marker else 0, spot))
        return min(found)[1] if found else None

    def centre(self, cell):
        x, y = self.search.square(cell)
        return ((x + .5) * 4096, (y + .5) * 4096, 0)

    def facing(self, cell, c):
        """Towards where a visitor comes from: back along the way in; outside a barrow, away from its door."""
        p = self.search.place(cell)
        if p['outside']:
            if not p['start']:
                return 0.0
            dx, dy = c['spot'][0] - p['start'][0], c['spot'][1] - p['start'][1]
        else:
            index = c['index']
            while index in p['before'] and math.dist(p['floor'].centres[index], c['spot']) < 400:
                index = p['before'][index]
            goal = p['floor'].centres[index]
            dx, dy = goal[0] - c['spot'][0], goal[1] - c['spot'][1]
        return round(math.degrees(math.atan2(dx, dy)) % 360, 1)

    def apart(self, key, spot):
        return min((math.dist(q['position'], spot) for q in self.placed if q['place'] == key), default=1e9)

    def pick(self, cell, need, good, score):
        """The best candidate that `good` accepts."""
        key = self.search.place(cell)['key']
        options = [c for c in self.spots(cell) if c['room'] >= need and good(c, self.apart(key, c['spot']))]
        return max(options, key=score) if options else None

    def put(self, site, cell, npc, c, role, **more):
        s, p = self.search, self.search.place(cell)
        spot = c['spot']
        height = MOTE_HEIGHT if npc in ('Mote', 'ElderMote') else 0
        real = s.grid[int(spot[0] // 4096), int(spot[1] // 4096)] if p['outside'] else cell
        entry = dict(npc=npc, role=role, cell='%06X:%s' % (real[1], proper(real[0])), cellName=s.official.name(real), outside=p['outside'],
                     position=[round(spot[0], 1), round(spot[1], 1), round(spot[2] + height, 1)], yaw=self.facing(cell, c),
                     onFoot=round(c['walk']), deep=round(c['walk'] / p['far'], 2) if not p['outside'] else None, room=round(c['room']), **more)
        self.placed.append(dict(entry, place=p['key'], position=[spot[0], spot[1], spot[2]], site=site['name']))
        site['refs'].append(entry)

    def husk(self, tier, ambush):
        """Weapons and enchantments are dealt out in turn, for the same mix in every part of the world."""
        n = self.counts[tier]; self.counts[tier] += 1
        weapon = WEAPONS[self.counts['weapon', ambush] % len(WEAPONS)]; self.counts['weapon', ambush] += 1
        magic = ''
        if n % ENCHANTED_EVERY[tier] == ENCHANTED_EVERY[tier] - 1:
            magic = ('_Cold', '_Poison')[self.counts[tier, 'magic'] % 2]; self.counts[tier, 'magic'] += 1
        return f'{tier}_{weapon}{magic}' + ('_Ambush' if ambush else '')

    def ambush_next(self):
        """A third of all Husks, those that find the room for it: a debt is made up at the next one."""
        return self.counts['ambush'] * 3 < self.counts['Husk'] + self.counts['Shadow'] + self.counts['Spectre'] + 1

    def place_husks(self, site, cells):
        tiers = ['Husk'] * site['husks'][0] + ['Shadow'] * site['husks'][1]
        # The stronger ones deeper in
        areas = [max(self.spots(c)[-1]['walk'], 1) if self.spots(c) and not self.search.is_outside(c) else len(self.spots(c)) for c in cells]
        total, plan = sum(areas), []
        if not total:
            self.notes.append(f"{site['name']}: no usable spot"); return
        for k in range(len(tiers)):
            at = (k + .6) / len(tiers) * total * .97
            for cell, area in zip(cells, areas):
                if at <= area:
                    break
                at -= area
            plan.append((cell, at))
        previous = None
        for k, ((cell, at), tier) in enumerate(zip(plan, tiers)):
            outside, choice, role = self.search.is_outside(cell), None, 'guard'
            wants = self.ambush_next()
            need = CLEARANCE['Ambush'] if wants else CLEARANCE['Husk']
            # One close pair in each group of four or more, and in each group outside
            if previous and k == len(tiers) - 1 and (len(tiers) >= 4 or outside):
                mate, home = previous
                choice = self.pick(home, need, lambda c, d: PAIR[0] <= math.dist(c['spot'], mate) <= PAIR[1] and abs(c['spot'][2] - mate[2]) < 80 and
                                   self.apart_but(home, c['spot'], mate) >= BETWEEN, lambda c: min(c['room'], 200))
                if choice:
                    cell, role = home, 'guard, a pair with the one before'
            if not choice:
                order = [(cell, at)] + [(c, None) for c in cells if c != cell]
                if outside:   # The nearest to the barrow's door, whichever cell that is in
                    order = [(c, None) for c in sorted(cells, key=lambda c: min((math.dist(q['spot'], self.door) for q in self.spots(c)), default=1e9))]
                for other, goal in order:
                    if outside:
                        score = lambda c: min(c['room'], 200) - abs(math.dist(c['spot'], self.door) - 1400) / 3
                    else:
                        score = lambda c: min(c['room'], 200) - (abs(c['walk'] - goal) / 8 if goal is not None else 0)
                    choice = self.pick(other, need, lambda c, d: d >= BETWEEN, score) or self.pick(other, CLEARANCE['Husk'], lambda c, d: d >= BETWEEN, score)
                    if choice:
                        cell = other; break
            if not choice:
                self.notes.append(f"{site['name']}: no room for a {tier}"); continue
            ambush = wants and choice['room'] >= CLEARANCE['Ambush']
            npc = self.husk(tier, ambush)
            self.counts['ambush'] += ambush
            self.put(site, cell, npc, choice, 'rises from the ground' if ambush else role, ambush=ambush)
            previous = (choice['spot'], cell)

    def apart_but(self, cell, spot, mate):
        key = self.search.place(cell)['key']
        return min((math.dist(q['position'], spot) for q in self.placed if q['place'] == key and math.dist(q['position'], mate) > 1), default=1e9)

    def last_room(self, site, cell, npc, need, role, **more):
        """Near the farthest point on foot, or near the location's boss when it has one, and never on the boss's own spot."""
        p = self.search.place(cell)
        self.spots(cell)
        # A boss near the way in is met at the very end, when the way leads back there: no guide to the last room
        bosses = [q for q, _ in p['boss']]
        guides = [q for q in bosses if p['start'] and math.dist(q, p['start']) > 2500]
        actors = [q for q, _ in p['actors']]
        nearest = lambda points, c: min((math.dist(q, c['spot']) for q in points), default=1e9)
        clear = lambda c, d: d >= BETWEEN and ('ref' not in more or nearest(bosses, c) >= KING_FROM_BOSS and nearest(actors, c) >= KING_FROM_ACTOR)
        def score(c):
            by_boss = min((math.dist(q, c['spot']) for q in guides), default=None)
            return min(c['room'], 300) + 1500 * c['walk'] / p['far'] - (max(0, by_boss - 1500) / 3 if by_boss is not None else 0)
        choice = self.pick(cell, need, clear, score) or self.pick(cell, CLEARANCE['Husk'], clear, score)
        if choice:
            self.put(site, cell, npc, choice, role, **more)
        else:
            self.notes.append(f"{site['name']}: no last room for {npc}")

    def place_maiden(self, site, cells, queen):
        key = self.search.place(cells[0])['key']
        maidens = [q['position'] for q in self.placed if q['npc'] in ('Maiden', 'Queen') and q['place'] == key]
        best = None
        for cell in cells:
            p = self.search.place(cell)
            free = self.spots(cell)
            def score(c):
                around = sum(1 for f in free if MOTES_FROM_MAIDEN[0] < math.dist(f['spot'], c['spot']) < MOTES_FROM_MAIDEN[1])
                return min(c['room'], 300) + min(around, 40) * 5 + (400 * c['walk'] / p['far'] if not p['outside'] else -math.dist(c['spot'][:2], self.centre(cell)[:2]) / 10)
            c = self.pick(cell, CLEARANCE['Maiden'], lambda c, d: d >= BETWEEN and
                          min((math.dist(c['spot'], m) for m in maidens), default=1e9) >= BETWEEN_MAIDENS, score)
            if c and (best is None or score(c) > best[0]):
                best = (score(c), cell, c)
        if not best:
            self.notes.append(f"{site['name']}: no spot for a Maiden"); return
        _, cell, maiden = best
        self.put(site, cell, 'Queen' if queen else 'Maiden', maiden, 'alone with her Motes', **({'ref': f'REF_Queen{queen}'} if queen else {}))
        for _ in range(site['motes']):
            options = [(c, other) for other in cells for c in self.spots(other)
                       if MOTES_FROM_MAIDEN[0] <= math.dist(c['spot'], maiden['spot']) <= MOTES_FROM_MAIDEN[1] and abs(c['spot'][2] - maiden['spot'][2]) < 250 and
                       self.apart(key, c['spot']) >= 280]
            if not options:
                self.notes.append(f"{site['name']}: no room for a Mote"); break
            # As far from each other as the ring allows, so that they surround her
            c, other = max(options, key=lambda q: min(self.apart(key, q[0]['spot']), 700))
            self.put(site, other, 'ElderMote' if queen else 'Mote', c, 'around her')

    def run(self):
        s, kings, queens = self.search, 0, 0
        for site in SITES:
            cells = [s.by_name[n.lower()] for n in site['cells']]
            self.ways = {} if s.is_outside(cells[0]) else s.ways_in(cells)
            site['refs'] = []
            self.door = self.barrow_door(cells, site['door'])
            if site['king']:
                kings += 1
                self.last_room(site, s.by_name[site['king'].lower()], 'King_' + KING_LOADOUTS[kings - 1], CLEARANCE['King'], 'last hall', ref=f'REF_King{kings}')
            if site['spectre']:
                self.last_room(site, s.by_name[site['spectre'].lower()], self.husk('Spectre', False), CLEARANCE['King'], 'last room', ambush=False)
            if site['maiden'] or site['queen']:
                where = site['queen'] or site['maiden']
                queens += bool(site['queen'])
                self.place_maiden(site, cells if where is True else [s.by_name[where.lower()]], queens if site['queen'] else 0)
            if sum(site['husks'][:2]):
                self.place_husks(site, cells)
            for _ in range(site['alone']):
                done = False
                for cell in cells:
                    c = self.pick(cell, CLEARANCE['Mote'], lambda c, d: d >= BETWEEN, lambda c: min(self.apart(s.place(cell)['key'], c['spot']), 2500) + c['room'])
                    if c:
                        self.put(site, cell, 'Mote', c, 'alone'); done = True; break
                if not done:
                    self.notes.append(f"{site['name']}: no room for a lone Mote")

def proper(plugin):
    return {'skyrim.esm': 'Skyrim.esm', 'update.esm': 'Update.esm', 'dawnguard.esm': 'Dawnguard.esm', 'hearthfires.esm': 'HearthFires.esm', 'dragonborn.esm': 'Dragonborn.esm'}[plugin]

def find(work):
    search = Search(work)
    print('active plugins read:', search.others['plugins'], 'unreadable:', search.others['errors'])
    chooser = Chooser(search)
    chooser.run()
    write(search)
    for note in chooser.notes:
        print('NOTE', note)
    for s in SITES:
        print(f"{s['name']:24}", ' '.join(f"{r['npc']}[{r['cellName']} {r['deep']} {r['room']}]" for r in s['refs']))
    print(Counter(r['npc'].split('_')[0] for s in SITES for r in s['refs']), 'ambush', sum(bool(r.get('ambush')) for s in SITES for r in s['refs']))

def write(search):
    o = search.official
    sites = []
    for s in SITES:
        cells = [search.by_name[n.lower()] for n in s['cells']]
        zone = o.link(cells[0], 'XEZN')
        flags = o.fields(zone)['DATA'][10] if zone else 0
        counts = Counter(r['npc'].split('_')[0] for r in s['refs'])
        sites.append(dict(site=s['name'], why=s['why'], cells=s['cells'], neverResets=bool(flags & 1),
                          holds=', '.join(f'{n} {k}' for k, n in counts.items()), refs=s['refs']))
    about = ['Written by find_placements.py; change SITES there, not this file. Placements.cs makes the records from it.',
             'npc: EditorID without TOTV_. position: x, y, z on the navmesh (Motes 40 higher). yaw: degrees clockwise from north, towards where a visitor comes from.',
             'onFoot: units from the way in; deep: the same as a share of the farthest point of the cell; room: units to the nearest edge of the floor (512 = more).',
             'ambush: linked to a DLC1GroundAmbush01 at the same spot. ref: a persistent King or Queen, by EditorID.']
    lines = ['{', ' "about": ' + json.dumps(about, indent=2).replace('\n', '\n '), ' ,"sites": [']
    for i, s in enumerate(sites):
        refs = s.pop('refs')
        lines.append('  ' + json.dumps(s)[:-1] + ', "refs": [')
        lines += ['    ' + json.dumps(r) + (',' if k < len(refs) - 1 else '') for k, r in enumerate(refs)]
        lines.append('  ]}' + (',' if i < len(sites) - 1 else ''))
    lines += [' ]', '}', '']
    open(OUT, 'w', encoding='utf-8', newline='\n').write('\n'.join(lines))

# ----------------------------------------------------------------------------------------------------------------------------------- checking
WANTED = [('Husks', 90, 110, ('Husk', 'Shadow', 'Spectre')), ('Kings', 5, 5, ('King',)), ('Maidens and Queens', 15, 25, ('Maiden', 'Queen')),
          ('Queens', 5, 5, ('Queen',)), ('Motes', 45, 65, ('Mote', 'ElderMote'))]

def check(work, plugin_path):
    search = Search(work); o = search.official
    sites = json.load(open(OUT, encoding='utf-8'))['sites']
    refs, errors = [], []
    for s in sites:
        for r in s['refs']:
            plugin, form = r['cell'].split(':')[1].lower(), int(r['cell'].split(':')[0], 16)
            refs.append(dict(r, site=s['site'], key=(plugin, form), tier=r['npc'].split('_')[0]))
    def test(good, text):
        if not good:
            errors.append(text)

    count = Counter(r['tier'] for r in refs)
    for name, low, high, tiers in WANTED:
        n = sum(count[t] for t in tiers)
        print(f'{name}: {n} (wanted {low} to {high})')
        test(low <= n <= high, f'{name}: {n}')
    husks = count['Husk'] + count['Shadow'] + count['Spectre']
    shares = [100 * count[t] / husks for t in ('Husk', 'Shadow', 'Spectre')]
    ambush = sum(bool(r.get('ambush')) for r in refs)
    print('Husk, Shadow, Spectre: %.0f, %.0f, %.0f percent (wanted 65, 28, 7); rising from the ground: %d of %d' % (*shares, ambush, husks))
    test(max(abs(a - b) for a, b in zip(shares, (65, 28, 7))) < 4 and .28 < ambush / husks < .38, 'mix')
    for t, every in ENCHANTED_EVERY.items():
        magic = [r['npc'] for r in refs if r['tier'] == t and ('_Cold' in r['npc'] or '_Poison' in r['npc'])]
        print(f"{t}: {len(magic)} of {count[t]} enchanted (wanted one in {every}), {sum('_Cold' in n for n in magic)} of them cold")
    test({r['ref'] for r in refs if r.get('ref')} == {f'REF_{k}{i}' for k in ('King', 'Queen') for i in range(1, 6)}, 'persistent names')

    heights, clear, reach = [], [], []
    for r in refs:
        name, spot = f"{r['site']} {r['npc']}", r['position']
        place = search.place(r['key'])
        floor = place['floor']
        lift = MOTE_HEIGHT if 'Mote' in r['tier'] else 0
        ground = (spot[0], spot[1], spot[2] - lift)
        found = [f for f in floor.under(*spot[:2]) if abs(f[1] - ground[2]) < NOT_A_FLOOR]
        test(len({round(f[1]) for f in found}) == 1, f'{name}: {len(found)} floors')
        if not found:
            continue
        index, height = min(found, key=lambda f: abs(f[1] - ground[2]))
        heights.append(ground[2] - height)
        test(abs(ground[2] - height) < 1, f'{name}: {ground[2] - height:.1f} above the navmesh')
        test(not floor.flags[index] & (WATER | DELETED_TRIANGLE | DOOR), f'{name}: on water or a door')
        room = floor.clearance(*ground)
        clear.append(room)
        test(room >= CLEARANCE['Ambush' if r.get('ambush') else 'Husk'] - 1, f'{name}: {room:.0f} to the edge')
        for problem in search.problems(r['key'], ground):
            errors.append(f'{name}: {problem}')
        if r['outside']:
            reach.append(search.reach(ground))
            test(reach[-1] >= 25, f'{name}: cut off, only {reach[-1]} cells to walk to')
            test(search.grid[int(spot[0] // 4096), int(spot[1] // 4096)] == r['key'], f'{name}: wrong cell')
        else:
            part = floor.part[index]
            doors = [floor.part[floor.nearest(d[0])] for d in place['load_doors']]
            test(part == floor.main() and part in doors, f'{name}: cut off from the doors')
    print(f'Height above the navmesh: {min(heights):.2f} to {max(heights):.2f}; nearest edge of the floor: {min(clear):.0f}; outside, cells to walk to: at least {min(reach)}')

    pairs = Counter()
    for i, a in enumerate(refs):
        for b in refs[i + 1:]:
            if a['outside'] != b['outside'] or not a['outside'] and a['key'] != b['key']:
                continue
            far = math.dist(a['position'], b['position'])
            kinds = {a['tier'], b['tier']}
            if kinds <= {'Maiden', 'Queen'}:
                test(far >= BETWEEN_MAIDENS, f"{a['site']} and {b['site']}: Maidens {far:.0f} apart")
            if kinds & {'Mote', 'ElderMote'}:
                test(far >= 275, f"{a['site']}: a Mote {far:.0f} from another")
            elif far < BETWEEN:
                pairs[a['npc'], b['npc'], a['site']] += 1
                test(PAIR[0] <= far <= PAIR[1] + 1, f"{a['site']}: {far:.0f} apart")
    print('Close pairs of Husks:', len(pairs))
    test(len(pairs) <= 12, 'too many pairs')
    for s in sites:
        tiers = Counter(r['npc'].split('_')[0] for r in s['refs'])
        test(tiers['Maiden'] + tiers['Queen'] <= 1 and tiers['Spectre'] + tiers['King'] <= 1, f"{s['site']}: too many great ones")
        test(not tiers['ElderMote'] or tiers['Queen'], f"{s['site']}: Elder Motes without a Queen")
    changed = {r['cellName']: search.place(r['key'])['changed'] for r in refs}
    print('Cells used:', len(changed), '- with navmesh changed by active plugins, and the spots still on it:', sum(bool(v) for v in changed.values()))

    if plugin_path:
        check_plugin(o, plugin_path, refs, test)
    print(*(f'ERROR {e}' for e in errors), sep='\n', end='\n' if errors else '')
    print('FAILED' if errors else 'All good')
    return bool(errors)

def check_plugin(o, path, refs, test):
    """What the built plugin really holds, read byte by byte and not through Mutagen."""
    mine = Plugin(path); ours = mine.name
    records = {r[2]: r for r in mine.walk({'CELL', 'WRLD', 'NPC_'})}
    names = {k: dict(mine.fields(r)).get('EDID', b'').rstrip(b'\0').decode() for k, r in records.items() if r[0] == 'NPC_' or r[0] == 'ACHR'}
    actors, objects = [r for r in records.values() if r[0] == 'ACHR'], [r for r in records.values() if r[0] == 'REFR']
    print(f'Plugin: {len(actors)} actors, {len(objects)} pieces of ambush furniture, {sum(r[0] == "CELL" for r in records.values())} cells, '
          f'{sum(r[0] == "WRLD" for r in records.values())} worldspace, masters {", ".join(mine.masters)}')
    test(mine.masters == MASTERS, 'masters')
    test(all(r[0] in ('CELL', 'WRLD', 'NPC_', 'ACHR', 'REFR') for r in records.values()), 'other kinds of records in the cells')
    persistent_cell = ('skyrim.esm', 0xD74)
    left = {(r['npc'], *(round(v, 1) for v in r['position'])): r for r in refs}
    test(len(left) == len(refs), 'two at the same spot')
    for a in actors:
        fields = mine.fields(a); one = dict(fields)
        base = mine.key(u32(one['NAME'])); data = struct.unpack('<6f', one['DATA'])
        want = left.pop((names.get(base, '').replace('TOTV_', ''), *(round(v, 1) for v in data[:3])), None)
        if base[0] != ours or not want:
            test(False, f'actor {a[2][1]:06X} is not in placements.json or has no creature of ours'); continue
        name = f"{want['site']} {want['npc']}"
        lasting = bool(want.get('ref') or want.get('ambush'))
        test(a[2][0] == ours and bool(a[1] & PERSISTENT) == lasting and a[5] == (8 if lasting else 9), f'{name}: flags or group')
        test(a[3] == (persistent_cell if lasting and want['outside'] else want['key']), f'{name}: in the wrong cell record')
        test(names[a[2]] == ('TOTV_' + want['ref'] if want.get('ref') else ''), f'{name}: EditorID')
        test(abs(math.degrees(data[5]) - want['yaw']) < .1 and data[3] == data[4] == 0, f'{name}: rotation')
        links = [d for k, d in fields if k == 'XLKR']
        test(len(links) == bool(want.get('ambush')), f'{name}: links')
        for link in links:
            to = records.get(mine.key(u32(link, 4)))
            furniture = dict(mine.fields(to)) if to and to[0] == 'REFR' else {}
            test(u32(link) == 0 and furniture and mine.key(u32(furniture['NAME'])) == AMBUSH_FURNITURE and furniture['DATA'] == one['DATA'] and
                 to[1] & PERSISTENT and to[3] == a[3], f'{name}: furniture')
    test(not left, f'missing in the plugin: {list(left)[:5]}')
    same = 0
    for r in records.values():
        if r[0] not in ('CELL', 'WRLD'):
            continue
        test(r[2] in o.records, f'{r[2]} is a new cell')
        here, there = Counter(), Counter()
        # Names are strings of this plugin's own; the maps of large references and offsets belong to the master's file
        skip = ('FULL', 'OFST', 'RNAM')
        index, old = o.records[r[2]]
        for plugin, record, out in ((mine, r, here), (o.plugins[index], old, there)):
            for kind, data in plugin.fields(record):
                if kind in skip:
                    continue
                if kind in ('XLCN', 'XEZN', 'LTMP', 'XCMO', 'XCAS', 'XCIM', 'XOWN', 'XCWT', 'XILL', 'CNAM', 'NAM2', 'NAM3', 'ZNAM', 'LTMP') and len(data) == 4 and u32(data):
                    data = plugin.key(u32(data))
                elif kind in ('XCLR',):
                    data = tuple(sorted(plugin.key(u32(data, i)) for i in range(0, len(data), 4)))
                elif kind == 'MHDT' and data[:4] == struct.pack('<f', -0.0):
                    data = bytes(4) + data[4:]   # Mutagen writes -0 as 0
                out[kind, data] += 1
        differs = {k for k, _ in (here - there) + (there - here)}
        same += not differs
        test(not differs, f'{o.name(r[2]) or r[2]}: {sorted(differs)} differ from the last official version')
    print(f'Cells and worldspaces equal to the last official version: {same}')

if __name__ == '__main__':
    if len(sys.argv) < 3 or sys.argv[1] not in ('find', 'check'):
        sys.exit(__doc__)
    os.makedirs(sys.argv[2], exist_ok=True)
    if sys.argv[1] == 'find':
        find(sys.argv[2])
    else:
        sys.exit(check(sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else None))
