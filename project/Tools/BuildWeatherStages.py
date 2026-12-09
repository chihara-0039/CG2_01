"""雨の水門遺跡と雪の天文台を、通常エディタで編集できる形式で生成する。

初回のみ生成する。エディタでの変更を捨てて再生成する場合だけ --rebuild を指定する。
旧3・4コースは保存し、本編の順序は CampaignCatalog を参照する。
"""
from pathlib import Path
import argparse
import copy
import json

from CampaignCatalog import FILES

ROOT = Path(__file__).resolve().parents[1]
STAGES = ROOT / 'Resources/Stages'
PARTS = [line for line in (STAGES / 'expeditionGrandTour.txt').read_text(encoding='utf-8-sig').splitlines()
         if line.startswith(('PART ', 'PARTCELL '))]
MOSS, COBBLE, TIMBER, SLATE, TEAL, MARBLE = 100, 102, 103, 105, 106, 107


class Course:
    """地形、回転範囲、回収物をまとめ、重複セルを残さず保存する。"""

    def __init__(self, name, size, preset):
        self.name, self.size, self.preset = name, size, preset
        self.cells, self.regions = {}, []

    def put(self, x, y, z, kind=2, variant=0, rotation=0):
        assert all(0 <= p < limit for p, limit in zip((x, y, z), self.size)), (x, y, z)
        self.cells[x, y, z] = kind, variant, rotation

    def deck(self, x0, x1, z0, z1, top, material=COBBLE):
        for x in range(x0, x1 + 1):
            for z in range(z0, z1 + 1):
                for y in (top - 1, top):
                    self.put(x, y, z, 2, material)

    def island(self, x0, x1, z0, z1, top, material=MOSS):
        # 外側ほど薄く、内側に岩盤を残した浮島。プレイ面は平らに保つ。
        for depth in range(min(top + 1, 4)):
            for x in range(x0 + depth, x1 - depth + 1):
                for z in range(z0 + depth, z1 - depth + 1):
                    self.put(x, top - depth, z, 2, material if depth == 0 else SLATE)

    def column(self, x, z, bottom, top, material=COBBLE):
        for y in range(bottom, top + 1):
            self.put(x, y, z, 2, material)

    def arch(self, x0, x1, z, floor, material=COBBLE, height=4):
        for x in (x0, x1):
            self.column(x, z, floor + 1, floor + height, material)
        for x in range(x0, x1 + 1):
            self.put(x, floor + height + 1, z, 2, material)

    def trail(self, points, floor, material=COBBLE):
        for (x0, z0), (x1, z1) in zip(points, points[1:]):
            assert x0 == x1 or z0 == z1
            for x in range(min(x0, x1), max(x0, x1) + 1):
                for z in range(min(z0, z1), max(z0, z1) + 1):
                    assert (x, floor, z) in self.cells, (x, floor, z)
                    self.put(x, floor, z, 2, material)

    def turn_bridge(self, x, z, size, floor, control, alternate, material):
        # 初期は南北向き。90度回すと、左右の固定島へ接続する。
        middle = x + size // 2
        self.deck(middle - 1, middle + 1, z, z + size - 1, floor, material)
        for edge in (z + 2, z + size - 3):
            self.arch(middle - 1, middle + 1, edge, floor, material, 3)
        self.regions.append((x, z, size, *control, *alternate))
        for position in (control, alternate):
            self.put(*position, 2, 5)

    def ladder(self, x, z, lower, upper):
        for y in range(lower + 1, upper + 1):
            self.put(x, y, z, 3)

    def bubble(self, x, y, z, slot):
        self.put(x, y, z, 5, 2 + (slot << 16))

    def save(self, rebuild):
        destination = STAGES / self.name
        if destination.exists() and not rebuild:
            print('Preserved edited course:', self.name)
            return
        lines = [' '.join(map(str, self.size)), 'VISUAL_STYLE Miniature',
                 f'PRESET "{self.preset}"',
                 'ENVIRONMENT 0.35 0.45 0.6 1 0.9 0.88 0.94 1 0.35 -1 0.25'] + PARTS
        lines += ['ROTATION ' + ' '.join(map(str, region)) for region in self.regions]
        lines += [f'{x} {y} {z} {kind} 0 {rotation} {variant}'
                  for (x, y, z), (kind, variant, rotation) in sorted(self.cells.items())]
        destination.write_text('\n'.join(lines) + '\n', encoding='utf-8')
        print(self.name, len(self.cells), 'cells;', len(self.regions), 'rotating sluices/galleries')


def build_rain(rebuild):
    c = Course(FILES[2], (68, 20, 56), 'Rain Sanctuary')
    # 水門を挟んだ3つの島。幅のある固定地形で休み、橋で進路を読む。
    c.island(4, 17, 25, 47, 3)
    c.island(31, 42, 25, 47, 3)
    c.island(56, 64, 25, 46, 3)
    c.turn_bridge(19, 29, 11, 3, (16, 4, 36), (32, 4, 36), COBBLE)
    c.turn_bridge(44, 29, 11, 3, (41, 4, 36), (57, 4, 36), TEAL)
    # 橋の両端には1マスの空間を残す。跳ぶか、道具で埋めて渡れる。
    c.arch(5, 16, 45, 3, MOSS)
    c.arch(32, 41, 44, 3, COBBLE)
    for x in (5, 16, 32, 41, 57, 63):
        c.column(x, 27, 4, 8, MOSS)
    # 青いタイルの水盤と苔の縁。主経路から外し、道の見通しを保つ。
    for x0 in (7, 33):
        for x in range(x0, x0 + 6):
            for z in range(39, 43):
                c.put(x, 3, z, 2, TEAL if x0 < x < x0 + 5 and 39 < z < 42 else COBBLE)
    # 最後の島は、屋根のない塔へ登ってゴール。北向き梯子の前後を空ける。
    c.deck(58, 63, 26, 32, 7, SLATE)
    c.ladder(60, 33, 3, 7)
    c.arch(58, 63, 27, 7, MOSS, 4)
    for x in (58, 63):
        c.column(x, 31, 8, 11, COBBLE)
    c.put(6, 4, 35, 7)
    for position in ((8, 4, 43), (24, 4, 34), (38, 4, 29), (60, 8, 29)):
        c.put(*position, 14, 1)
    for position in ((33, 4, 35), (58, 4, 37)):
        c.put(*position, 21)
    for position, slot in (((12, 4, 34), 2), ((10, 4, 29), 3), ((35, 4, 44), 4), ((61, 4, 43), 5)):
        c.bubble(*position, slot)
    c.put(62, 8, 29, 6)
    c.trail(((6, 35), (8, 35), (8, 43)), 3)
    c.trail(((8, 34), (17, 34)), 3)
    c.trail(((31, 34), (38, 34), (38, 29)), 3)
    c.trail(((38, 34), (42, 34)), 3)
    c.trail(((56, 34), (60, 34)), 3)
    c.trail(((60, 32), (60, 29), (62, 29)), 7)
    # 寄り道の木橋は崩れる足場。主経路のクリアには使わなくてよい。
    c.island(7, 13, 16, 22, 3)
    for z in (23, 24):
        for x in (9, 10):
            c.put(x, 3, z, 11)
    c.arch(7, 13, 18, 3, TIMBER, 3)
    c.bubble(10, 4, 20, 1)
    c.save(rebuild)


def build_snow(rebuild):
    c = Course(FILES[3], (76, 28, 64), 'Snow Observatory')
    # 雨の横長水門と違い、白い段丘を折り返して上る山型の構成。
    c.island(5, 21, 39, 56, 4, MARBLE)
    c.island(35, 49, 39, 55, 4, MARBLE)
    c.island(38, 49, 29, 38, 8, MARBLE)
    c.island(63, 71, 28, 44, 8, MARBLE)
    c.turn_bridge(23, 40, 11, 4, (20, 5, 47), (36, 5, 47), SLATE)
    c.turn_bridge(51, 30, 11, 8, (48, 9, 37), (70, 9, 37), SLATE)
    c.ladder(42, 39, 4, 8)
    # 氷の横断箇所には石の側道を残す。配置で滑る区間を覆うこともできる。
    for x in range(9, 18):
        for z in range(45, 49):
            c.put(x, 4, z, 12)
    for x in range(38, 47):
        for z in (43, 44):
            c.put(x, 4, z, 12)
    # 尾根の奥に天文台。門、列柱、金の目盛りで目的地を見分ける。
    c.deck(65, 70, 29, 35, 13, MARBLE)
    c.ladder(67, 36, 8, 13)
    c.arch(65, 70, 29, 13, SLATE, 5)
    for x, z in ((65, 34), (70, 34)):
        c.column(x, z, 14, 18, SLATE)
    # 丸い開口部を持つ天文台の屋根。上空からも水門の塔と区別できる。
    for x in range(63, 72):
        for z in range(28, 37):
            radius = (x - 67) ** 2 + (z - 32) ** 2
            if 8 <= radius <= 18:
                c.put(x, 19, z, 2, SLATE)
                c.put(x, 20, z, 2, MARBLE)
    for x, z in ((63, 32), (71, 32), (67, 28), (67, 36)):
        c.put(x, 21, z, 2, MARBLE)
    for x in (66, 69):
        c.put(x, 14, 31, 2, 5)
    # 雪をかぶった石塔は、通路の外側だけへ置く。
    for x, z, floor in ((6, 41, 4), (20, 54, 4), (36, 53, 4), (48, 30, 8), (70, 42, 8)):
        c.column(x, z, floor + 1, floor + 4, SLATE)
        c.put(x, floor + 5, z, 2, MARBLE)
    c.arch(6, 20, 54, 4, SLATE)
    c.put(8, 5, 52, 7)
    for position in ((18, 5, 42), (28, 5, 45), (44, 9, 32), (56, 9, 35), (67, 14, 32)):
        c.put(*position, 14, 1)
    for position in ((37, 5, 49), (44, 9, 37), (64, 9, 39)):
        c.put(*position, 21)
    for position, slot in (((8, 5, 43), 2), ((18, 5, 51), 3), ((47, 5, 51), 4), ((68, 9, 41), 5)):
        c.bubble(*position, slot)
    c.put(69, 14, 32, 6)
    c.trail(((8, 52), (8, 42), (18, 42), (18, 45), (21, 45)), 4, SLATE)
    c.trail(((35, 45), (37, 45), (37, 49), (42, 49), (42, 40)), 4, SLATE)
    c.trail(((42, 38), (42, 35), (44, 35), (44, 32)), 8, SLATE)
    c.trail(((44, 35), (49, 35)), 8, SLATE)
    c.trail(((63, 35), (64, 35), (64, 39), (67, 39), (67, 37)), 8, SLATE)
    c.trail(((67, 35), (67, 32), (69, 32)), 13, SLATE)
    c.save(rebuild)


def add_weather_presets():
    # 既存の雨・雪は編集せず、コース専用の設定だけ初回に追加する。
    path = ROOT / 'Resources/presets/weather_presets.json'
    presets = json.loads(path.read_text(encoding='utf-8-sig'))
    existing = {p['name'] for p in presets}
    for name, source, snow in (('Rain Sanctuary', 'Heavy Rain', False),
                               ('Snow Observatory', 'Snowy', True)):
        if name in existing:
            continue
        preset = copy.deepcopy(next(p for p in presets if p['name'] == source))
        preset.update(name=name, dayNightEnabled=False, particleEnabled=True, stormPreset='',
                      emitRate=95 if snow else 180, emitSize_x=22, emitSize_y=8, emitSize_z=22,
                      velocity_x=.012 if snow else -.025, velocity_y=-.038 if snow else -.22,
                      velocity_z=.008 if snow else .012, velocityRandom_x=.012, velocityRandom_y=.008,
                      velocityRandom_z=.012, particleLife=8 if snow else 2.4,
                      particleSize_x=.13 if snow else .018, particleSize_y=.13 if snow else .42,
                      particleSize_z=.13 if snow else .018, particleColor_a=.87 if snow else .52,
                      cloudDensity=.35 if snow else .65, cloudSize=1.5,
                      lightIntensity=.95 if snow else .88, cloudAltitudeOffset=7)
        if snow:
            preset.update(clearColor_r=.38, clearColor_g=.52, clearColor_b=.76,
                          skyColor_r=.66, skyColor_g=.80, skyColor_b=1.04, skyBrightness=.92,
                          lightColor_r=.88, lightColor_g=.95, lightColor_b=1)
        else:
            preset.update(clearColor_r=.17, clearColor_g=.27, clearColor_b=.38,
                          skyColor_r=.42, skyColor_g=.57, skyColor_b=.71, skyBrightness=.70,
                          lightColor_r=.78, lightColor_g=.89, lightColor_b=1)
        presets.append(preset)
    path.write_text(json.dumps(presets, ensure_ascii=False, indent=4) + '\n', encoding='utf-8')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--rebuild', action='store_true', help='新2コースを再生成する。編集した地形を置き換える。')
    args = parser.parse_args()
    build_rain(args.rebuild)
    build_snow(args.rebuild)
    add_weather_presets()
    (STAGES / 'sequence.txt').write_text('\n'.join(FILES) + '\n', encoding='utf-8')
