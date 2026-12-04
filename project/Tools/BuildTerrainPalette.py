"""エディタで選べる8種類の面取り地形と、共有テクスチャを生成する。"""
from pathlib import Path
from itertools import product
import math
import random
from PIL import Image, ImageDraw
from recover_models import Mesh

OUT = Path(__file__).resolve().parents[1]/'Resources/Models/TerrainPalette'
NAMES = ('moss', 'sandstone', 'cobble', 'timber', 'brick', 'slate', 'teal', 'marble')
COLORS = ((105,143,99),(221,187,135),(167,174,158),(167,115,64),(185,100,77),(100,122,139),(80,156,157),(225,223,203))

# 大きな色面と控えめな継ぎ目を使い、遠景で模様がちらつかないようにする。
def build_atlas():
    atlas = Image.new('RGB',(256*len(NAMES),256))
    rng = random.Random(1210)
    for index, base in enumerate(COLORS):
        tile = Image.new('RGB',(256,256),base)
        d = ImageDraw.Draw(tile)
        for y in range(256):
            d.line((0,y,255,y), fill=tuple(round(c*(1.03-.09*y/255)) for c in base))
        if index in (0,1,2,4,5,6):
            for row in range(4):
                width = 64 if index in (2,6) else 128
                for column in range(-1,5):
                    x = column*width+(width//2 if row%2 else 0)
                    shade = rng.uniform(.96,1.07)
                    d.rounded_rectangle((x+2,row*64+2,x+width-2,row*64+62),radius=6,
                        fill=tuple(min(255,round(c*shade)) for c in base),outline=tuple(round(c*.75) for c in base),width=2)
        if index==0:
            for _ in range(38):
                x,y=rng.randrange(256),rng.randrange(256)
                d.ellipse((x,y,x+18,y+9),fill=(119,157,88))
        if index==3:
            for x in range(0,256,51):
                d.line((x,0,x,255),fill=(111,74,44),width=3)
                d.line((x+5,0,x+5,255),fill=(198,149,91),width=2)
                for y in (31,114,202):
                    d.arc((x+14,y,x+38,y+38),50,280,fill=(141,93,50),width=2)
        if index==7:
            for n in range(5):
                points=[(x,round(n*66+12*math.sin(x*.025+n))) for x in range(256)]
                d.line(points,fill=(197,200,183),width=2)
        atlas.paste(tile,(index*256,0))
    atlas.save(OUT/'palette.png')

# 既存の当たり判定と同じ一辺1の範囲に、角を落とした形状を作る。
def build_block(name, tile):
    mesh=Mesh();mesh.lines=['# Original terrain palette: '+name, 'mtllib '+name+'.mtl']
    triangles=[]
    def quad(points):
        triangles.extend(((points[0],points[1],points[2]),(points[0],points[2],points[3])))
    for axis in range(3):
        others=[i for i in range(3) if i!=axis]
        for sign in (-1,1):
            points=[]
            for u,v in ((-1,-1),(-1,1),(1,1),(1,-1)):
                point=[0.,0.,0.];point[axis]=sign*.5
                point[others[0]]=u*.465;point[others[1]]=v*.465
                points.append(tuple(point))
            quad(points)
        for first,second in product((-1,1),repeat=2):
            points=[]
            for t,a,b in ((-.465,.5,.465),(.465,.5,.465),(.465,.465,.5),(-.465,.465,.5)):
                point=[0.,0.,0.];point[axis]=t;point[others[0]]=first*a;point[others[1]]=second*b
                points.append(tuple(point))
            quad(points)
    for signs in product((-1,1),repeat=3):
        triangles.append(tuple(tuple(signs[i]*(.5 if i==axis else .465) for i in range(3)) for axis in range(3)))
    for a,b,c in triangles:
        ab=[b[i]-a[i] for i in range(3)];ac=[c[i]-a[i] for i in range(3)]
        normal=(ab[1]*ac[2]-ab[2]*ac[1],ab[2]*ac[0]-ab[0]*ac[2],ab[0]*ac[1]-ab[1]*ac[0])
        center=[(a[i]+b[i]+c[i])/3 for i in range(3)]
        if sum(normal[i]*center[i] for i in range(3))<0:
            b,c=c,b
        axis=max(range(3),key=lambda i:abs(normal[i]))
        uv_axes=(0,2) if axis==1 else (2,1) if axis==0 else (0,1)
        uv=tuple(((tile+.02+.96*(p[uv_axes[0]]+.5))/8,.02+.96*(p[uv_axes[1]]+.5)) for p in (a,b,c))
        mesh.triangle(a,b,c,uv)
    (OUT/(name+'.obj')).write_text('\n'.join(mesh.lines)+'\n',encoding='utf-8')
    (OUT/(name+'.mtl')).write_text('newmtl material\nKd 1 1 1\nmap_Kd palette.png\n',encoding='utf-8')

# 素材の床と柱を歩いて比較できる、独立したエディタ用ステージ。
def build_showcase():
    path=OUT.parents[1]/'Stages/materialGarden.txt'
    cells={}
    for x in range(2,23):
        for z in range(2,19):
            cells[x,0,z]=(1,0)
    for index in range(8):
        origin_x=3+(index%4)*5
        origin_z=4+(index//4)*8
        for x in range(origin_x,origin_x+4):
            for z in range(origin_z,origin_z+5):
                cells[x,0,z]=(1,100+index)
        for y in range(1,4):
            cells[origin_x+3,y,origin_z+4]=(2,100+index)
    cells[12,1,2]=(6,0)
    cells[12,1,17]=(7,0)
    lines=['26 9 22','VISUAL_STYLE Miniature','PRESET "Sunny (Default)"']
    lines.extend(f'{x} {y} {z} {kind} 0 0 {variant}' for (x,y,z),(kind,variant) in sorted(cells.items()))
    path.write_text('\n'.join(lines)+'\n',encoding='utf-8')

# 天空遺跡の通常の石だけに使う配色。ギミックや複合パーツは呼び出し側で除外する。
def citadel_material_variant(x,y,z):
    if z <= 19:
        return 107 if y >= 8 else 105
    if y <= 3:
        return 100
    return 101 if (x//12+z//12)%2 == 0 else 102

if __name__=='__main__':
    OUT.mkdir(exist_ok=True)
    build_atlas()
    for index,name in enumerate(NAMES):
        build_block(name,index)
    build_showcase()
    print('Terrain palette: 8 materials, 44 triangles per block, one shared atlas')
