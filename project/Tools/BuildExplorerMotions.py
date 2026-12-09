"""探窟家の骨格へ、行動ごとの手付けに相当するポーズ列を生成する。"""
import math
import struct
import numpy as np

DURATIONS = {'Idle': 2.8, 'Walk': .9, 'Run': .62, 'Jump': .65, 'Fall': 1.2, 'Ladder': 1.1, 'StarGet': 4.0, 'LongJump': .75, 'AirDash': 1/6, 'WallJump': .45, 'GroundPound': .35}


# glTFのクォータニオンを、親子姿勢の計算に使う回転行列へ変換する。
def rotation_matrix(quaternion):
    x, y, z, w = quaternion
    return np.array(((1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)),
                     (2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)),
                     (2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y))))


# 行列から正規化したクォータニオンへ戻し、glTFに格納する。
def quaternion(matrix):
    m = matrix
    trace = np.trace(m)
    if trace > 0:
        s = math.sqrt(trace+1)*2
        q = np.array(((m[2,1]-m[1,2])/s, (m[0,2]-m[2,0])/s, (m[1,0]-m[0,1])/s, .25*s))
    else:
        i = int(np.argmax(np.diag(m)))
        j, k = (i+1)%3, (i+2)%3
        s = math.sqrt(max(1e-10, 1+m[i,i]-m[j,j]-m[k,k]))*2
        q = np.zeros(4)
        q[i], q[j], q[k] = .25*s, (m[j,i]+m[i,j])/s, (m[k,i]+m[i,k])/s
        q[3] = (m[k,j]-m[j,k])/s
    return q/np.linalg.norm(q)


# 関節の長さは保ち、手足の向きだけを目標方向へ合わせる。
def aim_rotation(original, target):
    a = np.array(original, dtype=float); a /= np.linalg.norm(a)
    b = np.array(target, dtype=float); b /= np.linalg.norm(b)
    cross = np.cross(a, b)
    dot = float(np.clip(a@b, -1, 1))
    if dot < -.99999:
        axis = np.cross(a, (0, 0, 1))
        if np.linalg.norm(axis) < .01:
            axis = np.cross(a, (1, 0, 0))
        axis /= np.linalg.norm(axis)
        return 2*np.outer(axis, axis)-np.eye(3)
    skew = np.array(((0, -cross[2], cross[1]), (cross[2], 0, -cross[0]), (-cross[1], cross[0], 0)))
    return np.eye(3)+skew+skew@skew/(1+dot)


# ポーズは世界方向で指定し、腕の左右や元モデルの関節軸への依存を避ける。
def pose_targets(name, time, duration):
    phase = math.tau*time/duration
    sine = math.sin(phase)
    targets = {}
    body_tilt, head_yaw, bob = 0., 0., 0.
    for side, sign in (('Left', 1), ('Right', -1)):
        leg_phase = phase if sign > 0 else phase+math.pi
        swing = math.sin(leg_phase)
        upper = (sign*.52, -1, .08)
        fore = (sign*.40, -.86, .35)
        thigh = (sign*.06, -1, 0)
        shin = (0, -1, 0)
        if name == 'Idle':
            upper = (sign*.52, -1, .08+.025*sine)
            fore = (sign*.40, -.86, .35+.025*sine)
            body_tilt = .018*sine
            head_yaw = .025*math.sin(phase)
        elif name in ('Walk', 'Run'):
            running = name == 'Run'
            amplitude = .72 if running else .38
            angle = amplitude*swing
            knee = angle-(.95 if running else .52)*max(0, swing)
            thigh = (sign*.06, -math.cos(angle), math.sin(angle))
            shin = (0, -math.cos(knee), math.sin(knee))
            upper = (sign*.48, -1, -swing*(.60 if running else .32))
            fore = (sign*.3, -.65 if running else -.86, .55-swing*.15)
            body_tilt = .14 if running else .035
            bob = (.028 if running else .012)*(1-math.cos(phase*2))
        elif name == 'Jump':
            progress = min(1, time/duration)
            fold = math.sin(progress*math.pi)*.65
            thigh = (sign*.08, -math.cos(fold), math.sin(fold))
            shin = (0, -math.cos(fold*.8), -math.sin(fold*.8))
            upper = (sign*.70, -.65, -.40)
            fore = (sign*.35, -.55, .5)
            body_tilt = .10*(1-progress)
        elif name in ('LongJump', 'AirDash'):
            progress = min(1, time/duration)
            stretch = math.sin(progress*math.pi)
            upper = (sign*.45, -.55, -.85)
            fore = (sign*.25, -.35, -.65)
            thigh = (sign*.10, -.8, .45 if sign > 0 else -.4)
            shin = (0, -.75, -.65)
            body_tilt = (.48 if name == 'LongJump' else .72)*(.75+.25*stretch)
            head_yaw = .015*math.sin(progress*math.pi)
        elif name == 'WallJump':
            # 壁を蹴った脚を伸ばし、反対の膝を引き上げる。
            progress = min(1, time/duration)
            upper = (sign*.72, -.45, -.35)
            fore = (sign*.35, -.5, .4)
            thigh = (sign*.12, -.55 if sign > 0 else -.95, .8 if sign > 0 else -.3)
            shin = (0, -.8, -.6 if sign > 0 else .15)
            body_tilt = -.18*(1-progress)
        elif name == 'GroundPound':
            # 腕を体の外へ出したまま膝を抱え、着地まで丸まった姿勢を保つ。
            upper = (sign*.65, -.6, .55)
            fore = (sign*.25, -.3, .9)
            thigh = (sign*.2, -.25, 1)
            shin = (0, -.65, -.8)
            body_tilt = .16 + .06*min(1, time/duration)
        elif name == 'Fall':
            upper = (sign*.95, -.35, .20+.05*sine)
            fore = (sign*.45, -.65, .35)
            thigh = (sign*.12, -.98, .16)
            shin = (0, -.9, -.3)
            body_tilt = .08
        elif name == 'Ladder':
            lift = .5+.5*swing
            upper = (sign*.22, .25+.75*lift, 1)
            fore = (sign*.12, .25+.45*lift, 1)
            thigh = (sign*.12, -.90, .35+.40*(1-lift))
            shin = (0, -.95, -.2)
            body_tilt = .05
        elif name == 'StarGet':
            blend = min(1, max(0, (time-.15)/.6))
            blend = blend*blend*(3-2*blend)
            if side == 'Right':
                upper = tuple(np.array(upper)*(1-blend)+np.array((-.95,.8,.12))*blend)
                fore = tuple(np.array(fore)*(1-blend)+np.array((-.55,.8,.12))*blend)
            else:
                upper = (.65, -.7, .1)
                fore = (.25, -.7, .35)
            body_tilt = -.035*blend
        targets[side+'Arm'] = (side+'ForeArm', upper)
        targets[side+'ForeArm'] = (side+'Hand', fore)
        targets[side+'UpLeg'] = (side+'Leg', thigh)
        targets[side+'Leg'] = (side+'Foot', shin)
    return targets, body_tilt, head_yaw, bob


# 全行動のポーズを同じ骨格から作り、独立した名前付きglTFアニメーションにする。
def append_explorer_motions(gltf, binary, buffer_index, bind):
    nodes = gltf['nodes']
    joint_nodes = gltf['skins'][0]['joints']
    by_name = {nodes[i]['name'].split(':')[-1]: i for i in joint_nodes}
    parents = {child: parent for parent, node in enumerate(nodes) for child in node.get('children', [])}
    base_rotation, base_matrix = {}, {}
    def base(node):
        if node not in base_rotation:
            source = nodes[node]
            local = rotation_matrix(source.get('rotation', (0,0,0,1)))
            affine = np.eye(4)
            affine[:3,:3] = local@np.diag(source.get('scale', (1,1,1)))
            affine[:3,3] = source.get('translation', (0,0,0))
            if node in parents:
                base(parents[node])
                base_rotation[node] = base_rotation[parents[node]]@local
                base_matrix[node] = base_matrix[parents[node]]@affine
            else:
                base_rotation[node], base_matrix[node] = local, affine
        return base_rotation[node]
    for node in joint_nodes:
        base(node)
    def add(values, width, kind):
        while len(binary)%4:
            binary.append(0)
        start = len(binary)
        flat = np.asarray(values, dtype='<f4').reshape(-1)
        binary.extend(flat.tobytes())
        gltf['bufferViews'].append({'buffer':buffer_index,'byteOffset':start,'byteLength':len(binary)-start})
        gltf['accessors'].append({'bufferView':len(gltf['bufferViews'])-1,'componentType':5126,'count':len(flat)//width,'type':kind})
        if kind == 'SCALAR':
            gltf['accessors'][-1].update(min=[float(flat.min())], max=[float(flat.max())])
        return len(gltf['accessors'])-1
    gltf['animations'] = []
    for name, duration in DURATIONS.items():
        times = np.linspace(0, duration, 33)
        tracks = {node: [] for node in joint_nodes}
        root_positions = []
        for time in times:
            targets, tilt, yaw, bob = pose_targets(name, float(time), duration)
            desired = {}
            tilt_matrix = rotation_matrix((math.sin(tilt/2),0,0,math.cos(tilt/2)))
            for suffix in ('Spine', 'Spine1', 'Spine2'):
                desired[by_name[suffix]] = tilt_matrix@base_rotation[by_name[suffix]]
            head_matrix = rotation_matrix((0,math.sin(yaw/2),0,math.cos(yaw/2)))
            desired[by_name['Head']] = head_matrix@base_rotation[by_name['Head']]
            for suffix, (child, direction) in targets.items():
                original = np.array(bind[child])-np.array(bind[suffix])
                desired[by_name[suffix]] = aim_rotation(original, direction)@base_rotation[by_name[suffix]]
            current = {}
            def visit(node):
                if node in current:
                    return current[node]
                parent = visit(parents[node]) if node in parents else np.eye(3)
                local = rotation_matrix(nodes[node].get('rotation', (0,0,0,1)))
                current[node] = desired.get(node, parent@local)
                if node in tracks:
                    q = quaternion(parent.T@current[node])
                    if tracks[node] and np.dot(q, tracks[node][-1]) < 0:
                        q = -q
                    tracks[node].append(q)
                return current[node]
            for node in joint_nodes:
                visit(node)
            root = by_name['Hips']
            parent = parents[root]
            offset = np.linalg.solve(base_matrix[parent][:3,:3], (0,bob,0))
            root_positions.append(np.array(nodes[root]['translation'])+offset)
        animation = {'name':name, 'samplers':[], 'channels':[]}
        input_index = add(times, 1, 'SCALAR')
        for node, values in tracks.items():
            sampler = len(animation['samplers'])
            animation['samplers'].append({'input':input_index,'output':add(values,4,'VEC4'),'interpolation':'LINEAR'})
            animation['channels'].append({'sampler':sampler,'target':{'node':node,'path':'rotation'}})
        sampler = len(animation['samplers'])
        animation['samplers'].append({'input':input_index,'output':add(root_positions,3,'VEC3'),'interpolation':'LINEAR'})
        animation['channels'].append({'sampler':sampler,'target':{'node':by_name['Hips'],'path':'translation'}})
        gltf['animations'].append(animation)
    return list(DURATIONS)
