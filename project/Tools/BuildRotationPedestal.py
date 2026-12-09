"""回転操作点の専用モデルを生成する。Y上方向・1セル内のOBJと共有カラーアトラス。"""
from pathlib import Path
import json
import math

from PIL import Image, ImageDraw
from recover_models import Mesh

OUT = Path(__file__).resolve().parents[1] / 'Resources/Models/RotationPedestal'
COLORS = ((84, 104, 115), (218, 213, 191), (200, 149, 62),
          (52, 175, 167), (36, 60, 69), (243, 219, 152))


class PedestalMesh:
    """部品名と色を保ち、三角形・法線・UVを一つのモデルへまとめる。"""

    def __init__(self):
        self.mesh = Mesh()
        self.mesh.lines = ['# Original rotation pedestal: stone, brass, turquoise',
                           'mtllib pedestal.mtl', 'usemtl pedestal']
        self.components = []

    def component(self, name):
        self.components.append(name)
        self.mesh.lines.append('o ' + name)

    def triangle(self, a, b, c, color):
        uv = ((color + .5) / len(COLORS), .5)
        self.mesh.triangle(a, b, c, (uv, uv, uv))

    def quad(self, points, color):
        self.triangle(points[0], points[1], points[2], color)
        self.triangle(points[0], points[2], points[3], color)

    def lathe(self, profile, color, segments=16, caps=True):
        # 外周から内周へ折り返す断面にも対応し、縁やくぼみを立体で作る。
        for (r0, y0), (r1, y1) in zip(profile, profile[1:]):
            for index in range(segments):
                a, b = math.tau * index / segments, math.tau * (index + 1) / segments
                self.quad(((r0 * math.cos(a), y0, r0 * math.sin(a)),
                           (r1 * math.cos(a), y1, r1 * math.sin(a)),
                           (r1 * math.cos(b), y1, r1 * math.sin(b)),
                           (r0 * math.cos(b), y0, r0 * math.sin(b))), color)
        if caps:
            for index in range(segments):
                a, b = math.tau * index / segments, math.tau * (index + 1) / segments
                radius, y = profile[0]
                self.triangle((0, y, 0), (radius * math.cos(a), y, radius * math.sin(a)),
                              (radius * math.cos(b), y, radius * math.sin(b)), color)
                radius, y = profile[-1]
                self.triangle((0, y, 0), (radius * math.cos(b), y, radius * math.sin(b)),
                              (radius * math.cos(a), y, radius * math.sin(a)), color)

    def box(self, at, size, color, yaw=0):
        # 既存の箱プリミティブの頂点・法線を、ハンドルの支柱方向へ回す。
        temporary = Mesh()
        temporary.box(size=size)
        for line in temporary.lines[1:]:
            if line.startswith(('v ', 'vn ')):
                x, y, z = map(float, line.split()[1:])
                x, z = x * math.cos(yaw) - z * math.sin(yaw), x * math.sin(yaw) + z * math.cos(yaw)
                if line.startswith('v '):
                    x, y, z = x + at[0], y + at[1], z + at[2]
                line = line.split()[0] + f' {x:.6f} {y:.6f} {z:.6f}'
            if line.startswith('vt '):
                line = f'vt {(color + .5) / len(COLORS):.6f} 0.5'
            if line.startswith('f '):
                line = 'f ' + ' '.join('/'.join(str(int(value) + self.mesh.vertex_count) for value in item.split('/'))
                                        for item in line.split()[1:])
            self.mesh.lines.append(line)
        self.mesh.vertex_count += temporary.vertex_count

    def torus(self, radius, tube, y, color):
        for sector in range(24):
            for side in range(6):
                def point(u, v):
                    return ((radius + tube * math.cos(v)) * math.cos(u), y + tube * math.sin(v),
                            (radius + tube * math.cos(v)) * math.sin(u))
                a, b = math.tau * sector / 24, math.tau * (sector + 1) / 24
                c, d = math.tau * side / 6, math.tau * (side + 1) / 6
                self.quad((point(a, c), point(a, d), point(b, d), point(b, c)), color)

    def arrow(self, start, end):
        # 上面の曲線矢印。画像に頼らず、斜めからも読める金色の面を作る。
        radius, half_width, y = .284, .026, .258
        for index in range(18):
            a = math.radians(start + (end - start) * index / 18)
            b = math.radians(start + (end - start) * (index + 1) / 18)
            self.quad((( (radius-half_width)*math.cos(a),y,(radius-half_width)*math.sin(a)),
                       ( (radius-half_width)*math.cos(b),y,(radius-half_width)*math.sin(b)),
                       ( (radius+half_width)*math.cos(b),y,(radius+half_width)*math.sin(b)),
                       ( (radius+half_width)*math.cos(a),y,(radius+half_width)*math.sin(a))), 5)
        angle = math.radians(end)
        center = (radius * math.cos(angle), radius * math.sin(angle))
        radial, tangent = (math.cos(angle), math.sin(angle)), (-math.sin(angle), math.cos(angle))
        tip = (center[0] + tangent[0] * .065, y, center[1] + tangent[1] * .065)
        inner = (center[0] - radial[0] * .065 - tangent[0] * .02, y,
                 center[1] - radial[1] * .065 - tangent[1] * .02)
        outer = (center[0] + radial[0] * .065 - tangent[0] * .02, y,
                 center[1] + radial[1] * .065 - tangent[1] * .02)
        self.triangle(tip, outer, inner, 5)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    mesh = PedestalMesh()
    mesh.component('Stone_Base')
    mesh.lathe(((.43, -.5), (.49, -.46), (.49, -.36), (.42, -.31)), 0, 8)
    mesh.component('Carved_Column')
    mesh.lathe(((.31, -.31), (.28, -.25), (.235, .04), (.29, .10)), 1, 8)
    mesh.component('Brass_Crown')
    mesh.lathe(((.31, .08), (.40, .12), (.40, .21), (.36, .25)), 2, 24)
    mesh.component('Turquoise_Inlay')
    mesh.lathe(((.335, .249), (.335, .254)), 3, 24)
    mesh.box((0, -.07, -.27), (.22, .13, .02), 4)
    mesh.box((0, -.07, -.282), (.15, .075, .008), 3)
    mesh.component('Turn_Arrows')
    mesh.arrow(10, 140)
    mesh.arrow(190, 320)
    mesh.component('Handwheel')
    mesh.lathe(((.065, .255), (.065, .395)), 2, 16)
    mesh.torus(.19, .026, .397, 2)
    for angle in (0, math.tau / 3, math.tau * 2 / 3):
        mesh.box((.105 * math.cos(angle), .397, .105 * math.sin(angle)), (.175, .028, .032), 5, angle)
        mesh.box((.19 * math.cos(angle), .444, .19 * math.sin(angle)), (.043, .08, .043), 4, angle)
    mesh.lathe(((.045, .395), (.045, .44)), 3, 12)
    (OUT / 'pedestal.obj').write_text('\n'.join(mesh.mesh.lines) + '\n', encoding='utf-8')
    (OUT / 'pedestal.mtl').write_text('newmtl pedestal\nKa 0.15 0.15 0.15\nKd 1 1 1\nKs 0.4 0.4 0.4\nNs 64\nmap_Kd palette.png\n', encoding='utf-8')
    atlas = Image.new('RGB', (len(COLORS) * 32, 32))
    draw = ImageDraw.Draw(atlas)
    for index, color in enumerate(COLORS):
        draw.rectangle((index * 32, 0, index * 32 + 31, 31), fill=color)
    atlas.save(OUT / 'palette.png')
    vertices = [tuple(map(float, line.split()[1:])) for line in mesh.mesh.lines if line.startswith('v ')]
    bounds = [[min(p[axis] for p in vertices), max(p[axis] for p in vertices)] for axis in range(3)]
    assert all(low >= -.501 and high <= .501 for low, high in bounds), bounds
    manifest = {'name': 'Rotation Pedestal', 'triangles': mesh.mesh.vertex_count // 3,
                'bounds': bounds, 'components': mesh.components, 'axis': 'Y-up', 'cellSize': 1,
                'texture': 'palette.png', 'purpose': 'Primary and alternate rotation controls'}
    (OUT / 'asset.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(manifest))


if __name__ == '__main__':
    main()
