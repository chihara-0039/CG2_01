"""回転橋の先で、跳び石・大跳び・壁蹴り・急降下を試せる導入コース。"""
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'Resources/Stages/rotationHarbor.txt'
if OUT.exists() and '--rebuild' not in sys.argv:
    print('Preserved existing rotationHarbor.txt')
    raise SystemExit(0)
cells = {}


def put(x, y, z, kind, variant=0):
    cells[x, y, z] = (kind, variant)


def island(x0, x1, z0, z1, top=1):
    for x in range(x0, x1 + 1):
        for z in range(z0, z1 + 1):
            for y in range(top + 1):
                put(x, y, z, 1)


# 最初の島と回転橋は残し、回転で北の鍵へ向かう導入を維持する。
island(3, 9, 9, 15)
island(23, 29, 9, 15)
island(14, 20, 2, 4)
island(11, 21, 11, 13)
island(15, 17, 14, 17)
put(8, 2, 12, 2)
put(17, 2, 3, 2)
put(5, 2, 12, 7)
put(5, 2, 10, 14, 1)
put(19, 2, 3, 14, 1)
put(7, 2, 14, 5, 2 + (2 << 16))
put(20, 2, 2, 5, 2 + (3 << 16))
put(25, 2, 12, 21)

# 一マスのすき間で通常ジャンプを試してから、大跳び・空中ダッシュの谷へ。
island(31, 35, 10, 14)
island(40, 50, 3, 17)
put(28, 2, 14, 5, 2 + (3 << 16))
put(41, 2, 12, 21)

# 高台は壁蹴りの練習場所。右の梯子からも登れ、急降下で星へ戻れる。
island(42, 48, 3, 6, top=3)
for y in (2, 3):
    put(47, y, 7, 3)
put(45, 4, 4, 14, 1)
put(45, 2, 12, 6)

# 踏み切り端と星へ向かう着地点を石畳で区別する。
for x in (28, 29, 34, 35, 40, 41):
    for z in range(10, 15):
        put(x, 1, z, 2, 102)
for x in range(44, 47):
    for z in range(9, 14):
        put(x, 1, z, 2, 102)

parts = [line for line in (ROOT / 'Resources/Stages/expeditionGrandTour.txt')
         .read_text(encoding='utf-8-sig').splitlines() if line.startswith(('PART ', 'PARTCELL '))]
lines = ['54 12 24', 'VISUAL_STYLE Miniature', 'PRESET "Sunny (Default)"',
         'ENVIRONMENT 0.35 0.45 0.6 1 0.9 0.88 0.94 1 0.35 -1 0.25', *parts,
         'ROTATION 11 7 11 8 2 12 17 2 3']
lines += [f'{x} {y} {z} {kind} 0 0 {variant}'
          for (x, y, z), (kind, variant) in sorted(cells.items())]
OUT.write_text('\n'.join(lines) + '\n', encoding='utf-8')
print(f'Created rotationHarbor.txt: {len(cells)} cells, 3 keys, 2 checkpoints')
