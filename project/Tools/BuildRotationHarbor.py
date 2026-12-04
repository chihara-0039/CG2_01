# 回転で橋の接続先を変える導入マップ。実験マップと既存の編集データは保持する。
from pathlib import Path
import sys
root=Path(__file__).resolve().parents[1]
out=root/'Resources/Stages/rotationHarbor.txt'
if out.exists() and '--rebuild' not in sys.argv:
 print('Preserved existing rotationHarbor.txt')
 raise SystemExit(0)
cells={}
def put(x,y,z,kind,variant=0): cells[x,y,z]=(kind,variant)
def floor(x0,x1,z0,z1):
 for x in range(x0,x1+1):
  for z in range(z0,z1+1):
   for y in (0,1): put(x,y,z,1)
floor(3,9,9,15)
floor(23,29,9,15)
floor(14,20,2,4)
floor(11,21,11,13)
floor(15,17,14,17)
put(8,2,12,2);put(17,2,3,2)
put(5,2,12,7)
for x,z in [(5,10),(16,12),(19,3)]: put(x,2,z,14,1)
put(7,2,14,5,2+(2<<16))
put(20,2,2,5,2+(3<<16))
put(27,2,12,6)
parts=[l for l in (root/'Resources/Stages/expeditionGrandTour.txt').read_text(encoding='utf-8-sig').splitlines() if l.startswith(('PART ','PARTCELL '))]
lines=['33 9 26','VISUAL_STYLE Miniature','PRESET "Sunny (Default)"']+parts
lines+=['ROTATION 11 7 11 8 2 12 17 2 3']
lines+=[f'{x} {y} {z} {kind} 0 0 {variant}' for (x,y,z),(kind,variant) in sorted(cells.items())]
out.write_text('\n'.join(lines)+'\n',encoding='utf-8')
print('Created rotationHarbor.txt',len(cells),'cells')
