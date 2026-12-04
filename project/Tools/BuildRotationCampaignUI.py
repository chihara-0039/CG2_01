# 回転ステージの案内だけを、既存の空の旅UIに合わせて生成する。
from pathlib import Path
from PIL import Image
from AdventureTheme import sheet, text, INK, TEAL
root=Path(__file__).resolve().parents[1]
out=root/'Resources/UI/campaign'
im=Image.new('RGBA',(960,72));d=sheet(im,(0,0,956,67))
text(d,(18,6),'風見の橋',25,INK,True)
text(d,(18,38),'台座で島を回して北の鍵へ。3個集めて、東のスターへ。',20,TEAL)
im.save(out/'objective-0.png')
im=Image.new('RGBA',(960,72));d=sheet(im,(0,0,956,67))
text(d,(18,6),'天空の回転遺跡',25,INK,True)
text(d,(18,38),'3基の回転回廊をつなぎ、6個の鍵と神殿のスターへ。',20,TEAL)
im.save(out/'objective-1.png')
for pad in (False,True):
 im=Image.new('RGBA',(1000,40));d=sheet(im,(0,0,996,35))
 label='左スティック 移動   A ジャンプ   台座の近くで Y 回転 / LB+Y 逆回転   LB 道具袋' if pad else 'WASD 移動   Space ジャンプ   台座の近くで F 回転 / Shift+F 逆回転   B 道具袋'
 text(d,(14,6),label,18)
 im.save(out/('rotation-play-pad.png' if pad else 'rotation-play.png'))
