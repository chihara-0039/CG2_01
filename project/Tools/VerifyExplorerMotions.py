"""モーションの関節参照・時刻・回転・ループ端点を検証する。"""
from pathlib import Path
import json
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
MODEL = ROOT/'Resources/Models/Explorer/explorer.gltf'
LOOPS = {'Idle', 'Walk', 'Run', 'Fall', 'Ladder'}
EXPECTED = LOOPS | {'Jump', 'StarGet', 'LongJump', 'AirDash', 'WallJump', 'GroundPound'}


def verify():
    data = json.loads(MODEL.read_text(encoding='utf-8'))
    buffers = [(MODEL.parent/buffer['uri']).read_bytes() for buffer in data['buffers']]
    def read(index):
        accessor = data['accessors'][index]
        view = data['bufferViews'][accessor['bufferView']]
        width = {'SCALAR': 1, 'VEC3': 3, 'VEC4': 4}[accessor['type']]
        offset = view.get('byteOffset', 0)+accessor.get('byteOffset', 0)
        return np.frombuffer(buffers[view['buffer']], dtype='<f4', offset=offset,
                             count=accessor['count']*width).reshape(-1, width)
    assert {animation['name'] for animation in data['animations']} == EXPECTED
    joints = set(data['skins'][0]['joints'])
    results = []
    for animation in data['animations']:
        animated = set()
        changed = 0
        for channel in animation['channels']:
            assert channel['target']['node'] in joints
            sampler = animation['samplers'][channel['sampler']]
            times = read(sampler['input'])[:,0]
            values = read(sampler['output'])
            assert len(times) == len(values) and len(times) > 2
            assert times[0] == 0 and np.all(np.diff(times) > 0)
            assert np.isfinite(values).all()
            if channel['target']['path'] == 'rotation':
                assert np.allclose(np.linalg.norm(values, axis=1), 1, atol=.0001)
                assert np.all((values[1:]*values[:-1]).sum(axis=1) >= 0)
                if animation['name'] in LOOPS:
                    assert abs(float(values[0]@values[-1])) > .99999
                animated.add(channel['target']['node'])
                if not np.allclose(values, values[0], atol=.0001):
                    changed += 1
            elif animation['name'] in LOOPS:
                assert np.allclose(values[0], values[-1], atol=.0001)
        assert animated == joints and changed > 0
        results.append({'name': animation['name'], 'duration': float(times[-1]),
                        'animatedJoints': changed, 'finiteNormalizedRotations': True,
                        'loopSeamChecked': animation['name'] in LOOPS})
    output = ROOT.parent/'generated/explorer-motions-review'
    output.mkdir(exist_ok=True, parents=True)
    (output/'asset-verification.json').write_text(json.dumps({'success': True, 'motions': results}), encoding='utf-8')
    print(json.dumps({'success': True, 'motions': results}))

if __name__ == '__main__':
    verify()
