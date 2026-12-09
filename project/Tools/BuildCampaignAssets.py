"""編集済みマップから選択模型・名前・目標案内・手帳を更新する。地形や操作UIは変更しない。"""
from pathlib import Path
import subprocess
import sys

from PIL import Image
from AdventureTheme import sheet, text, INK, MUTED
from CampaignCatalog import NAMES, OBJECTIVES, ENGLISH_LABELS
from recover_models import Mesh, FONT

FONT.setdefault('H', [17, 17, 17, 31, 17, 17, 17])

ROOT = Path(__file__).resolve().parents[1]


def main():
    for script, arguments in (('BuildStagePreviews.py', []),
                               ('BuildAdventureUI.py', ['--selection-only']),
                               ('BuildJournalResult.py', ['--pages-only'])):
        subprocess.run([sys.executable, str(Path(__file__).parent / script), *arguments], check=True)
    # 旧遺跡の直行プレイにも、その地形・鍵数の手帳を残す。
    journal = ROOT / 'Resources/Models/Journal'
    for name in ('report', 'map', 'cover-art'):
        for extension in ('obj', 'mtl'):
            source = journal / f'{name}-1.{extension}'
            target = journal / f'{name}-7.{extension}'
            if not target.exists():
                target.write_text(source.read_text(encoding='utf-8').replace(f'{name}-1', f'{name}-7'), encoding='utf-8')
    for index, (title, detail, label) in enumerate(zip(NAMES, OBJECTIVES, ENGLISH_LABELS)):
        image = Image.new('RGBA', (960, 72))
        draw = sheet(image, (0, 0, 956, 67))
        text(draw, (20, 10), f'{index + 1:02}  {title}', 23, INK, True)
        text(draw, (20, 40), detail, 17, MUTED)
        image.save(ROOT / f'Resources/UI/campaign/objective-{index}.png')
        mesh = Mesh()
        mesh.text(f'{index + 1:02} {label}', .48)
        (ROOT / f'Resources/Models/Recovery/campaignLabel{index}.obj').write_text(
            '\n'.join(mesh.lines) + '\n', encoding='utf-8')


if __name__ == '__main__':
    main()
