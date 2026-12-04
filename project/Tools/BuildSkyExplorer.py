"""丸みのある探検家のメッシュを新規生成し、既存の骨格とモーションへ接続する。"""
from pathlib import Path
import json
import math
import struct
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'Resources/Models/Work/human/walk.gltf'
OUT = ROOT / 'Resources/Models/Explorer'
COLORS = {
    'skin': (.98, .76, .57, 1), 'cheek': (.96, .43, .35, 1),
    'hair': (.19, .085, .045, 1), 'coat': (.69, .57, .39, 1),
    'cream': (.89, .80, .61, 1), 'dark': (.17, .19, .16, 1),
    'scarf': (.61, .28, .16, 1), 'gold': (.72, .55, .27, 1),
    'lens': (.28, .49, .48, 1), 'white': (1, .98, .90, 1),
    'leather': (.29, .17, .095, 1), 'helmet': (.76, .65, .43, 1),
    'sole': (.115, .105, .085, 1), 'metal': (.40, .45, .41, 1),
}


# 単色・単一関節の三角形を色別のメッシュへ集約する。
class ExplorerMesh:
    def __init__(self, joints):
        self.joints = joints
        self.parts = {}

    def triangle(self, points, normals, bone, color):
        vertices = self.parts.setdefault(color, [])
        for point, normal in zip(points, normals):
            vertices.append((*point, *normal, self.joints[bone]))

    # 楕円体の滑らかな法線で、顔・服・靴を柔らかく見せる。
    def ellipsoid(self, center, radius, bone, color, rings=10, segments=16):
        def vertex(row, column):
            latitude = math.pi * row / rings
            longitude = math.tau * column / segments
            direction = np.array((math.sin(latitude)*math.cos(longitude), math.cos(latitude), math.sin(latitude)*math.sin(longitude)))
            normal = direction / np.array(radius)
            normal /= np.linalg.norm(normal)
            return tuple(np.array(center)+direction*np.array(radius)), tuple(normal)
        for row in range(rings):
            for column in range(segments):
                points = [vertex(row, column), vertex(row+1, column), vertex(row+1, column+1), vertex(row, column+1)]
                for indices in ((0, 2, 1), (0, 3, 2)):
                    if (row == 0 and indices == (0, 3, 2)) or (row == rings-1 and indices == (0, 2, 1)):
                        continue
                    triangle = [points[i] for i in indices]
                    self.triangle([p[0] for p in triangle], [p[1] for p in triangle], bone, color)

    # ポーチ・上着・靴底は角を丸めた箱にし、球の寄せ集めに見せない。
    def rounded_box(self, center, size, bone, color):
        local = ExplorerMesh(self.joints)
        local.ellipsoid((0, 0, 0), (1, 1, 1), bone, color, 6, 12)
        radius = np.array(size) / 2
        exponent = .35
        for vertices in local.parts.values():
            for x, y, z, nx, ny, nz, joint in vertices:
                direction = np.array((x, y, z))
                point = np.sign(direction) * np.abs(direction)**exponent
                normal = np.sign(direction) * np.abs(direction)**(2-exponent) / radius
                normal /= np.linalg.norm(normal)
                position = np.array(center) + point * radius
                self.parts.setdefault(color, []).append((*position, *normal, joint))

    # 腕や脚を、既存の関節位置の間に沿った丸い形で作る。
    def limb(self, start, end, width, bone, color):
        center = (np.array(start)+np.array(end))/2
        direction = np.array(end)-np.array(start)
        length = np.linalg.norm(direction)
        up = direction/length
        side = np.cross(up, (0, 0, 1))
        side /= np.linalg.norm(side)
        forward = np.cross(side, up)
        local = ExplorerMesh(self.joints)
        local.ellipsoid((0, 0, 0), (width, length*.60, width), bone, color, 8, 12)
        rotation = np.column_stack((side, up, forward))
        for vertices in local.parts.values():
            for x, y, z, nx, ny, nz, joint in vertices:
                position = center+rotation@np.array((x,y,z))
                normal = rotation@np.array((nx,ny,nz))
                self.parts.setdefault(color, []).append((*position, *normal, joint))


# 厚手の短い上着、革装備、足元の補強で探窟用の服装を作る。
def build_delver_clothing(mesh, bind):
    mesh.rounded_box((0, .675, .025), (.40, .37, .29), 'Spine2', 'coat')
    mesh.rounded_box((0, .66, .174), (.115, .27, .025), 'Spine2', 'dark')
    mesh.ellipsoid((0, .51, .035), (.17, .105, .13), 'Hips', 'dark')
    for side in ('Left', 'Right'):
        mesh.limb(bind[side+'Arm'], bind[side+'ForeArm'], .085, side+'Arm', 'coat')
        mesh.limb(bind[side+'ForeArm'], bind[side+'Hand'], .071, side+'ForeArm', 'cream')
        hand = bind[side+'Hand']
        cuff = hand*.72 + bind[side+'ForeArm']*.28
        mesh.ellipsoid(cuff, (.064, .070, .075), side+'ForeArm', 'leather', 6, 12)
        mesh.ellipsoid(hand, (.086, .078, .082), side+'Hand', 'leather', 8, 12)
        mesh.ellipsoid(hand+np.array((0, -.017, .065)), (.057, .049, .020), side+'Hand', 'coat', 6, 12)
        mesh.limb(bind[side+'UpLeg'], bind[side+'Leg'], .081, side+'UpLeg', 'dark')
        mesh.limb(bind[side+'Leg'], bind[side+'Foot'], .068, side+'Leg', 'cream')
        shin = bind[side+'Leg']*.58 + bind[side+'Foot']*.42
        mesh.ellipsoid(shin, (.078, .113, .077), side+'Leg', 'leather', 8, 12)
        for height in (-.045, .045):
            mesh.ellipsoid(shin+np.array((0, height, .072)), (.065, .017, .014), side+'Leg', 'gold', 6, 12)
        foot = bind[side+'Foot']+np.array((0, -.003, .036))
        mesh.rounded_box(foot, (.212, .13, .294), side+'Foot', 'leather')
        mesh.rounded_box(foot+np.array((0, -.046, 0)), (.222, .035, .302), side+'Foot', 'sole')
        mesh.ellipsoid(foot+np.array((0, .005, .098)), (.105, .053, .066), side+'Foot', 'coat', 6, 12)

    # 襟、胸の合わせ、肩紐を重ね、近景でも厚みを読むことができるようにする。
    mesh.ellipsoid((0, .86, .02), (.148, .033, .13), 'Spine2', 'scarf', 8, 16)
    for sign in (-1, 1):
        mesh.limb((sign*.12, .835, .145), (sign*.06, .72, .181), .030, 'Spine2', 'cream')
        mesh.limb((sign*.145, .82, .146), (sign*.13, .56, .173), .020, 'Spine2', 'leather')
        mesh.rounded_box((sign*.139, .70, .184), (.039, .055, .015), 'Spine2', 'gold')
    mesh.limb((-.14, .82, .18), (.13, .58, .19), .017, 'Spine2', 'leather')
    mesh.rounded_box((.065, .765, .183), (.07, .075, .018), 'Spine2', 'cream')

    # 腰ベルト・留め金・左右の道具袋は腰の関節へ固定する。
    mesh.rounded_box((0, .535, .025), (.395, .052, .31), 'Hips', 'leather')
    mesh.rounded_box((0, .535, .187), (.078, .062, .018), 'Hips', 'gold')
    mesh.rounded_box((0, .535, .199), (.042, .029, .012), 'Hips', 'dark')
    for sign in (-1, 1):
        mesh.rounded_box((sign*.211, .51, .018), (.118, .145, .128), 'Hips', 'leather')
        mesh.rounded_box((sign*.211, .557, .03), (.124, .043, .136), 'Hips', 'coat')
        mesh.ellipsoid((sign*.211, .535, .099), (.011, .014, .008), 'Hips', 'gold', 6, 8)

    # 背面にもリュック、寝具、水筒と小さな道具を配置する。
    mesh.rounded_box((0, .73, -.205), (.375, .40, .22), 'Spine2', 'coat')
    mesh.rounded_box((0, .89, -.219), (.393, .083, .238), 'Spine2', 'leather')
    mesh.rounded_box((0, .68, -.324), (.216, .14, .040), 'Spine2', 'cream')
    for x in (-.128, .128):
        mesh.rounded_box((x, .73, -.326), (.029, .31, .025), 'Spine2', 'leather')
    mesh.ellipsoid((0, .975, -.218), (.218, .064, .068), 'Spine2', 'cream', 8, 16)
    for x in (-.117, .117):
        mesh.ellipsoid((x, .975, -.218), (.018, .068, .072), 'Spine2', 'leather', 6, 12)
    mesh.ellipsoid((-.232, .70, -.20), (.055, .098, .064), 'Spine2', 'metal', 8, 12)
    mesh.rounded_box((-.232, .796, -.20), (.045, .025, .043), 'Spine2', 'gold')
    mesh.limb((.218, .58, -.21), (.218, .955, -.21), .015, 'Spine2', 'leather')
    mesh.ellipsoid((.218, .94, -.21), (.090, .022, .025), 'Spine2', 'metal', 6, 12)


# 顔のかわいらしさを残し、丸い作業帽を厚みのある探窟ヘルメットへ替える。
def build_delver_head(mesh):
    mesh.ellipsoid((0, 1.106, .005), (.272, .275, .244), 'Head', 'skin', 14, 24)
    mesh.ellipsoid((0, 1.265, -.025), (.282, .165, .240), 'Head', 'hair', 10, 20)
    mesh.ellipsoid((0, 1.397, -.025), (.291, .145, .254), 'Head', 'helmet', 10, 20)
    mesh.ellipsoid((0, 1.337, -.025), (.301, .019, .265), 'Head', 'leather', 6, 20)
    mesh.ellipsoid((0, 1.337, .17), (.270, .018, .130), 'Head', 'helmet', 6, 20)
    mesh.rounded_box((0, 1.521, -.025), (.036, .025, .277), 'Head', 'leather')
    for sign in (-1, 1):
        mesh.ellipsoid((sign*.273, 1.105, .012), (.055, .080, .060), 'Head', 'skin', 8, 12)
        mesh.rounded_box((sign*.273, 1.298, -.04), (.060, .096, .11), 'Head', 'helmet')
    # ゴーグルとつばの間は前回の修正と同様に空けておく。
    mesh.ellipsoid((0, 1.245, -.005), (.259, .016, .245), 'Head', 'leather', 8, 20)
    mesh.ellipsoid((0, 1.245, .261), (.042, .012, .013), 'Head', 'gold', 6, 12)
    for x in (-.095, .095):
        mesh.ellipsoid((x, 1.139, .229), (.038, .054, .022), 'Head', 'dark', 8, 12)
        mesh.ellipsoid((x-.010, 1.158, .249), (.011, .014, .007), 'Head', 'white', 6, 8)
        mesh.ellipsoid((x*1.54, 1.065, .205), (.047, .023, .014), 'Head', 'cheek', 6, 12)
        mesh.ellipsoid((x, 1.245, .263), (.060, .049, .022), 'Head', 'gold', 8, 12)
        mesh.ellipsoid((x, 1.248, .280), (.045, .034, .012), 'Head', 'lens', 8, 12)
    mesh.ellipsoid((0, 1.081, .248), (.039, .034, .040), 'Head', 'skin', 8, 12)
    mesh.ellipsoid((0, 1.020, .228), (.036, .012, .009), 'Head', 'hair', 6, 12)
    mesh.rounded_box((0, 1.402, .231), (.090, .075, .038), 'Head', 'leather')
    mesh.ellipsoid((0, 1.402, .259), (.035, .029, .014), 'Head', 'gold', 8, 12)
    mesh.ellipsoid((0, 1.402, .271), (.025, .021, .009), 'Head', 'white', 8, 12)


# 元データは変更せず、アニメーションの参照を保った新しいglTFを保存する。
def build():
    OUT.mkdir(exist_ok=True)
    gltf = json.loads(SOURCE.read_text(encoding='utf-8'))
    joints = {gltf['nodes'][node]['name'].split(':')[-1]: i for i, node in enumerate(gltf['skins'][0]['joints'])}
    accessor = gltf['accessors'][gltf['skins'][0]['inverseBindMatrices']]
    view = gltf['bufferViews'][accessor['bufferView']]
    source_data = (SOURCE.parent/gltf['buffers'][view['buffer']]['uri']).read_bytes()
    offset = accessor.get('byteOffset', 0)+view.get('byteOffset', 0)
    bind = {}
    for name, index in joints.items():
        matrix = np.array(struct.unpack_from('<16f', source_data, offset+index*64)).reshape((4,4), order='F')
        bind[name] = np.linalg.inv(matrix)[:3,3]
    mesh = ExplorerMesh(joints)
    build_delver_clothing(mesh, bind)
    build_delver_head(mesh)
    binary = bytearray()
    buffer_index = len(gltf['buffers'])
    def add(values, kind, width, component=5126):
        while len(binary)%4: binary.append(0)
        start = len(binary)
        code = 'f' if component==5126 else 'H'
        binary.extend(struct.pack('<'+code*len(values), *values))
        gltf['bufferViews'].append({'buffer':buffer_index,'byteOffset':start,'byteLength':len(binary)-start})
        gltf['accessors'].append({'bufferView':len(gltf['bufferViews'])-1,'componentType':component,'count':len(values)//width,'type':kind})
        return len(gltf['accessors'])-1
    primitives = []
    gltf['materials'] = []
    for color, vertices in mesh.parts.items():
        attributes = {
            'POSITION': add([v[i] for v in vertices for i in range(3)], 'VEC3', 3),
            'NORMAL': add([v[i] for v in vertices for i in range(3,6)], 'VEC3',3),
            'TEXCOORD_0': add([.5,.5]*len(vertices),'VEC2',2),
            'JOINTS_0': add([j for v in vertices for j in (v[6],0,0,0)],'VEC4',4,5123),
            'WEIGHTS_0': add([1,0,0,0]*len(vertices),'VEC4',4),
        }
        positions=np.array([v[:3] for v in vertices])
        gltf['accessors'][attributes['POSITION']].update(min=positions.min(axis=0).tolist(),max=positions.max(axis=0).tolist())
        primitives.append({'attributes':attributes,'material':len(gltf['materials'])})
        gltf['materials'].append({'name':color,'pbrMetallicRoughness':{'baseColorFactor':COLORS[color],'metallicFactor':0,'roughnessFactor':.85}})
    gltf['meshes']=[{'name':'SkyExplorer','primitives':primitives}]
    # 元モデルの骨格・アニメーション用バッファは専用フォルダへコピーして自己完結させる。
    for index, buffer in enumerate(gltf['buffers']):
        name=f'rig-{index}.bin'
        (OUT/name).write_bytes((SOURCE.parent/buffer['uri']).read_bytes())
        buffer['uri']=name
    gltf['images']=[];gltf['textures']=[];gltf['samplers']=[]
    from BuildExplorerMotions import append_explorer_motions
    motion_names = append_explorer_motions(gltf, binary, buffer_index, bind)
    gltf['buffers'].append({'uri':'explorer.bin','byteLength':len(binary)})
    gltf['asset']['generator']='CG2 original Sky Explorer mesh / existing compatible animation rig'
    (OUT/'explorer.bin').write_bytes(binary)
    (OUT/'explorer.gltf').write_text(json.dumps(gltf,separators=(',',':')),encoding='utf-8')
    print('Motions:', ', '.join(motion_names))
    print(f'Explorer: {sum(len(v) for v in mesh.parts.values())//3} triangles, {len(primitives)} colors')

if __name__=='__main__':
    build()
