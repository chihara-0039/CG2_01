# 回転ステージの案内だけを、既存の空の旅UIに合わせて生成する。
from pathlib import Path
from PIL import Image
from AdventureTheme import sheet, text, INK, TEAL
from CampaignCatalog import NAMES, OBJECTIVES
root=Path(__file__).resolve().parents[1]
out=root/'Resources/UI/campaign'
im=Image.new('RGBA',(960,72));d=sheet(im,(0,0,956,67))
text(d,(18,6),'風見の橋',25,INK,True)
text(d,(18,38),OBJECTIVES[0],17,TEAL)
im.save(out/'objective-0.png')
im=Image.new('RGBA',(960,72));d=sheet(im,(0,0,956,67))
text(d,(18,6),NAMES[1],25,INK,True)
text(d,(18,38),OBJECTIVES[1],20,TEAL)
im.save(out/'objective-1.png')
for pad in (False,True):
 im=Image.new('RGBA',(1000,40));d=sheet(im,(0,0,996,35))
 label='左スティック 移動 / RT+A 大跳び   RS押込 空中ダッシュ   Y 回転 / LB+Y 逆回転   LB 道具袋' if pad else 'WASD 移動   Space 跳ぶ / Shift+Space 大跳び   X 空中ダッシュ   F 回転 / Shift+F 逆回転   B 道具袋'
 text(d,(14,6),label,16)
 im.save(out/('rotation-play-pad.png' if pad else 'rotation-play.png'))
