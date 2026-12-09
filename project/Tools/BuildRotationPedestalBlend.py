"""Blenderのバックグラウンド実行で、台座の編集用blendと単体確認画像を保存する。"""
from pathlib import Path
import math
import bpy
from mathutils import Vector

OUT = Path(__file__).resolve().parents[1] / 'Resources/Models/RotationPedestal'
REVIEW = OUT.parents[3] / 'generated/pedestal-review'


def main():
    bpy.ops.object.select_all(action='SELECT')
    bpy.ops.object.delete(use_global=False)
    bpy.ops.wm.obj_import(filepath=str(OUT / 'pedestal.obj'), forward_axis='NEGATIVE_Z', up_axis='Y',
                          use_split_objects=True, use_split_groups=False)
    parts = [obj for obj in bpy.context.scene.objects if obj.type == 'MESH']
    for obj in parts:
        for slot in obj.material_slots:
            material = slot.material.copy()
            slot.material = material
            shader = material.node_tree.nodes.get('Principled BSDF')
            if shader:
                metal = 'Brass' in obj.name or 'Handwheel' in obj.name or 'Arrows' in obj.name
                shader.inputs['Metallic'].default_value = .65 if metal else 0
                shader.inputs['Roughness'].default_value = .29 if metal else .74
    for image in bpy.data.images:
        if image.source == 'FILE':
            image.pack()
    scene = bpy.context.scene
    scene.render.engine = 'BLENDER_EEVEE'
    scene.render.resolution_x = 768
    scene.render.resolution_y = 768
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = 'PNG'
    scene.render.film_transparent = False
    scene.world.color = (.055, .075, .085)
    scene.view_settings.view_transform = 'AgX'
    bpy.ops.object.camera_add(location=(1.8, -2.3, 2.1))
    camera = bpy.context.object
    camera.name = 'Asset_Preview_Camera'
    camera.rotation_euler = (Vector((0, 0, 0)) - camera.location).to_track_quat('-Z', 'Y').to_euler()
    camera.data.type = 'ORTHO'
    camera.data.ortho_scale = 1.65
    scene.camera = camera
    for name, location, power, color, size in (
            ('Key', (2, -3, 4), 350, (1, .89, .74), 3),
            ('Fill', (-3, -1, 2), 220, (.65, .85, 1), 3),
            ('Rim', (1, 3, 3), 380, (.67, 1, .95), 2)):
        bpy.ops.object.light_add(type='AREA', location=location)
        light = bpy.context.object
        light.name = name
        light.data.energy, light.data.color, light.data.shape, light.data.size = power, color, 'DISK', size
        light.rotation_euler = (-light.location).to_track_quat('-Z', 'Y').to_euler()
    bpy.ops.object.select_all(action='DESELECT')
    for obj in parts:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT / 'pedestal.blend'))
    REVIEW.mkdir(parents=True, exist_ok=True)
    scene.render.filepath = str(REVIEW / 'asset-preview.png')
    bpy.ops.render.render(write_still=True)
    print('Saved editable pedestal and asset preview:', OUT)


if __name__ == '__main__':
    main()
