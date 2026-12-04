# 3つの回転回廊と高低差で巡る、大型の空中遺跡を生成する。
from pathlib import Path
import sys,json
root=Path(__file__).resolve().parents[1]
out=root/'Resources/Stages/rotationCitadel.txt'
if out.exists() and '--rebuild' not in sys.argv:
 print('Preserved existing rotationCitadel.txt');raise SystemExit(0)
cells={}
def put(x,y,z,t=1,v=0,r=0):
 assert 0<=x<84 and 0<=y<24 and 0<=z<64
 cells[x,y,z]=(t,v,r)
def slab(x0,x1,z0,z1,top):
 # 草の張り出しと、内側へ細くなる石の下面。落下先になる外向きの段差は作らない。
 for depth in range(min(4,top+1)):
  for x in range(x0+depth,x1-depth+1):
   for z in range(z0+depth,z1-depth+1):
    if min(x-x0,x1-x)+min(z-z0,z1-z)<2:continue
    put(x,top-depth,z,1)
def deck(x0,x1,z0,z1,top):
 for y in (top-1,top):
  for x in range(x0,x1+1):
   for z in range(z0,z1+1):put(x,y,z,2,0)
def column(x,z,low,high):
 for y in range(low,high+1):put(x,y,z,2)
 # 少し広い柱頭で、遠景でもアーチの輪郭を読むことができる。
 for dx,dz in [(0,0),(1,0),(-1,0),(0,1),(0,-1)]:put(x+dx,high+1,z+dz,2)
def arch_z(x0,x1,z,base,height=5):
 column(x0,z,base+1,base+height);column(x1,z,base+1,base+height)
 for x in range(x0,x1+1):put(x,base+height+2,z,2)
 for x in range(x0+1,x1):put(x,base+height+3,z,2,5)
def arch_x(x,z0,z1,base,height=4):
 column(x,z0,base+1,base+height);column(x,z1,base+1,base+height)
 for z in range(z0,z1+1):put(x,base+height+2,z,2)
def path(points,top):
 for (x0,z0),(x1,z1) in zip(points,points[1:]):
  assert x0==x1 or z0==z1
  for x in range(min(x0,x1),max(x0,x1)+1):
   for z in range(min(z0,z1),max(z0,z1)+1):
    if (x,top,z) in cells:put(x,top,z,2)
# 下層の出発広場、泉の広場、上層テラス、北の庭、神殿前広場。
slab(4,18,43,58,3);slab(34,49,41,55,3)
slab(39,51,35,40,6);slab(39,51,8,19,6);slab(67,80,9,25,6)
# 回廊Aは東西、Bは南北、Cは東西へ回すと次の島へ接続する。
deck(25,27,40,52,3)
deck(39,51,26,28,6)
deck(58,60,9,21,6)
regions=[(20,40,13,17,4,48,36,4,48),(39,21,13,47,7,36,42,7,16),(53,9,13,50,7,17,69,7,11)]
# 回る橋そのものにも石の門を立て、方向の変化がシルエットで分かるようにする。
for z in (42,50):
 for x in (25,27):
  for y in range(4,8):put(x,y,z,2)
 for x in range(25,28):put(x,8,z,2,5)
for x in (41,49):
 for z in (26,28):
  for y in range(7,11):put(x,y,z,2)
 for z in range(26,29):put(x,11,z,2,5)
for z in (11,19):
 for x in (58,60):
  for y in range(7,11):put(x,y,z,2)
 for x in range(58,61):put(x,11,z,2,5)
# 回転の台座は固定地面に置き、通行の中心線から外す。
for region in regions:
 for x,y,z in (region[3:6],region[6:9]):put(x,y,z,2,5)
# 出発門と中央回廊。門の下は通常の身長で通れる。
arch_z(5,17,55,3);arch_x(16,44,50,3)
arch_x(36,43,49,3);arch_z(35,48,54,3)
# 北の庭園は列柱の間を抜ける。中央の視線軸は神殿へ向けて開ける。
for z in (9,18):
 for x in (40,43,47,50):column(x,z,7,10)
 for x in range(40,51):put(x,12,z,2)
# 泉は本筋の横に置き、石の縁と青い水面を作る。
for x in range(43,50):
 for z in range(49,55):
  put(x,4,z,2 if x in (43,49) or z in (49,54) else 12)
for y in range(5,8):put(46,y,52,26)
# 上層へ登る梯子と、遠景の目印となる神殿。
for y in range(4,7):put(42,y,41,3)
for x in range(70,80):
 for z in range(11,21):
  for y in range(7,12):
   if x in (70,79) or z in (11,20):
    if z==20 and 73<=x<=75 and y<=10:continue
    if x==70 and 14<=z<=17 and y<=10:continue
    if z==11 and (71<=x<=73 or 75<=x<=78) and 8<=y<=10:continue
    if x==79 and (13<=z<=15 or 17<=z<=18) and 8<=y<=10:continue
    put(x,y,z,2)
deck(70,79,11,20,12)
for y in range(7,13):put(74,y,21,3)
for x,z in [(70,11),(79,11),(70,20),(79,20)]:column(x,z,13,17)
for x in range(70,80):put(x,19,11,2,5);put(x,19,20,2,5)
for z in range(11,21):put(70,19,z,2,5);put(79,19,z,2,5)
# 金の段状破風。星と違う形で目的地の建物を強調する。
for inset in range(4):
 for x in range(71+inset,79-inset):put(x,20+inset,11,2,5)
# 低層の寄り道庭。崩れる道はジャンプでも渡れるため、回収パーツで広げられる。
slab(6,14,36,40,3)
for x in range(9,12):
 for z in (41,42):put(x,3,z,11)
arch_z(6,14,37,3,3)
# タイルの導線。固定足場の主要なルートだけ色を変える。
path([(8,53),(8,46),(18,46)],3)
path([(34,46),(42,46),(42,49)],3)
path([(42,39),(47,39),(47,38)],6)
path([(45,19),(45,12),(49,12),(49,15),(51,15)],6)
path([(67,15),(68,15),(68,23),(74,23)],6)
path([(72,16),(77,16)],12)
# 道具は攻略の補助。鍵は6個、チェックポイントは主要な区切りに置く。
put(8,4,46,7)
keys=[(9,4,53),(26,4,46),(47,7,38),(45,7,12),(59,7,15),(72,13,16)]
for x,y,z in keys:put(x,y,z,14,1)
for x,y,z in [(42,4,49),(45,7,17),(68,7,19)]:put(x,y,z,21)
for x,y,z,slot in [(12,4,55,2),(9,4,38,3),(41,7,17,4),(69,7,23,5)]:put(x,y,z,5,2+(slot<<16))
put(77,13,16,6)
parts=[]
for line in (root/'Resources/Stages/expeditionGrandTour.txt').read_text(encoding='utf-8-sig').splitlines():
 if line.startswith('PART 5 '):line='PART 5 2 0.96 0.78 0.35 SKY-FRAME'
 if line.startswith(('PART ','PARTCELL ')):parts.append(line)
lines=['84 24 64','VISUAL_STYLE Miniature','PRESET "Sunny (Default)"','ENVIRONMENT 0.48 0.68 0.88 1 0.94 1 0.96 0.88 0.45 -1 0.35']+parts
# 形状は保ち、通常の石だけを遺跡の区域に合う素材へ置き換える。
from BuildTerrainPalette import citadel_material_variant
for position,(kind,variant,rotation) in list(cells.items()):
 if kind==2 and variant==0:
  cells[position]=(kind,citadel_material_variant(*position),rotation)
lines+=['ROTATION '+' '.join(map(str,r)) for r in regions]
lines+=[f'{x} {y} {z} {t} 0 {r} {v}' for (x,y,z),(t,v,r) in sorted(cells.items())]
out.write_text('\n'.join(lines)+'\n',encoding='utf-8')
print('Created',out.name,len(cells),'cells,',len(regions),'rotating galleries,',len(keys),'keys')
