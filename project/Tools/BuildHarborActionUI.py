"""導入コースの現在地に合わせる、キーボード・パッド共通の操作帯。"""
from pathlib import Path
from PIL import Image
from AdventureTheme import sheet, font, INK, badge_star

OUT = Path(__file__).resolve().parents[1] / 'Resources/UI/campaign'
GUIDES = (
    ('台座へ  Fで回転 / Shift+Fで逆回転。すき間はSpaceでジャンプ。',
     '台座へ  Yで回転 / LB+Yで逆回転。すき間はAでジャンプ。'),
    ('跳び石  前に進みながらSpace。端の近くで踏み切ろう。',
     '跳び石  左スティックで進みながらA。端の近くで踏み切ろう。'),
    ('向こう岸へ  Shift+Spaceで大跳び / Spaceの後にXで空中ダッシュ。',
     '向こう岸へ  RT+Aで大跳び / Aの後に右スティック押込で空中ダッシュ。'),
    ('見晴らし台  壁の近くで空中Space＝壁蹴り。右の梯子でも登れるよ。',
     '見晴らし台  壁の近くで空中A＝壁蹴り。右の梯子でも登れるよ。'),
    ('空から着地  高台の鍵を取ったら下の星へ。空中Ctrlで急降下！',
     '空から着地  高台の鍵を取ったら下の星へ。空中Bで急降下！'),
    ('最後の鍵は奥の見晴らし台へ。鍵が3個そろったらスターを目指そう。',
     '最後の鍵は奥の見晴らし台へ。鍵が3個そろったらスターを目指そう。'),
)

for index, variants in enumerate(GUIDES):
    for pad, message in enumerate(variants):
        image = Image.new('RGBA', (1000, 40))
        draw = sheet(image, (0, 0, 994, 34))
        badge_star(draw, 21, 17, 10)
        size = 18
        while draw.textlength(message, font=font(size)) > 944:
            size -= 1
        draw.text((42, 4), message, font=font(size), fill=INK)
        image.save(OUT / f'harbor-guide-{index}{"-pad" if pad else ""}.png')
print('Created 12 contextual action guides')
