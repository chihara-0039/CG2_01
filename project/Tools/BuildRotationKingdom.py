"""建物・広場ごと回す王都を生成する。編集済みデータの再生成は --rebuild のみ。"""
import argparse

from BuildWeatherStages import Course, STAGES, MOSS, COBBLE, SLATE, MARBLE, TEAL

FILE = 'rotationKingdom.txt'


def build(rebuild=False):
    c = Course(FILE, (128, 32, 116), 'Sunny (Default)')
    # 固定側の出発港、中継広場、上段テラス、北庭、星の神殿。
    c.island(6, 22, 79, 102, 4, MOSS)
    c.island(58, 75, 78, 99, 4, MOSS)
    c.island(61, 75, 64, 77, 8, COBBLE)
    c.island(62, 83, 22, 36, 8, MOSS)
    c.island(107, 123, 22, 45, 8, MARBLE)

    # 33角の街区。細い橋ではなく、街路・広場・大時計が一体で回転する。
    c.island(36, 44, 70, 102, 4, COBBLE)
    c.island(30, 50, 79, 93, 4, COBBLE)
    for z in (73, 99):
        c.arch(36, 44, z, 4, MARBLE, 6)
    for x in (36, 44):
        for z in (80, 84, 88, 92):
            c.column(x, z, 5, 10, MARBLE)
        for z in range(79, 94):
            for dx in (0, 1, 2):
                c.put(x + (dx if x == 36 else -dx), 12, z, 2, TEAL)
    # 時計塔は中央の通りから外す。文字盤は同じエディタ用セルで構成する。
    for x in range(46, 51):
        for z in range(84, 89):
            for y in range(5, 23):
                c.put(x, y, z, 2, SLATE if y < 16 else MARBLE)
    for y in range(17, 22):
        for z in range(84, 89):
            radius = (y - 19) ** 2 + (z - 86) ** 2
            c.put(51, y, z, 2, COBBLE if radius <= 4 else SLATE)
    for y, z in ((19, 86), (20, 86), (21, 86), (19, 87)):
        c.put(52, y, z, 2, MARBLE)
    for inset in range(3):
        c.deck(45 + inset, 51 - inset, 83 + inset, 89 - inset, 24 + inset, SLATE)
    c.column(48, 86, 27, 29, MARBLE)
    c.trail(((40, 70), (40, 102)), 4, MARBLE)
    c.regions.append((24, 70, 33, 21, 5, 89, 59, 5, 89))

    # 25角の列柱神殿。東西向きの地形を南北に回し、上の庭へ通す。
    c.island(59, 83, 46, 54, 8, SLATE)
    c.island(63, 79, 42, 58, 8, SLATE)
    for x in (62, 68, 74, 80):
        for z in (46, 54):
            c.column(x, z, 9, 14, MARBLE)
    for z in (46, 54):
        for x in range(60, 83):
            c.put(x, 16, z, 2, TEAL)
    c.arch(65, 77, 43, 8, MARBLE, 6)
    c.arch(65, 77, 57, 8, MARBLE, 6)
    c.trail(((59, 50), (83, 50)), 8, MARBLE)
    c.regions.append((59, 38, 25, 73, 9, 66, 73, 9, 34))

    # 21角の空中書庫。左右へ回すと星の神殿に接続する。
    c.island(91, 99, 22, 42, 8, COBBLE)
    c.island(87, 103, 27, 37, 8, COBBLE)
    for z in (24, 40):
        c.arch(91, 99, z, 8, SLATE, 6)
    for x in (89, 101):
        for z in (29, 35):
            c.column(x, z, 9, 13, MARBLE)
        for z in range(28, 37):
            c.put(x, 15, z, 2, TEAL)
    c.trail(((95, 22), (95, 42)), 8, MARBLE)
    c.regions.append((85, 22, 21, 81, 9, 35, 109, 9, 35))
    for region in c.regions:
        for control in (region[3:6], region[6:9]):
            c.put(*control, 2, 101)

    # 固定地形の目印と高低差。主要な歩行線と梯子の前後は空ける。
    c.arch(7, 21, 100, 4, MOSS, 5)
    c.arch(59, 74, 97, 4, MOSS, 5)
    c.arch(63, 81, 23, 8, MARBLE, 5)
    c.ladder(66, 78, 4, 8)
    c.deck(112, 121, 25, 34, 14, MARBLE)
    c.ladder(117, 35, 8, 14)
    for x, z in ((112, 25), (121, 25), (112, 33), (121, 33)):
        c.column(x, z, 15, 21, SLATE)
    for x in range(112, 122):
        c.put(x, 23, 25, 2, MARBLE)
    for z in range(25, 34):
        c.put(112, 23, z, 2, MARBLE)
        c.put(121, 23, z, 2, MARBLE)

    c.put(10, 5, 86, 7)
    # 移動する鍵は回転中心か、回転後の主経路に来る位置へ配置する。
    for position in ((12, 5, 96), (40, 5, 86), (40, 5, 77), (69, 9, 70),
                     (71, 9, 50), (77, 9, 29), (95, 9, 32), (114, 15, 30)):
        c.put(*position, 14, 1)
    for position in ((63, 5, 93), (69, 9, 73), (78, 9, 26), (110, 9, 37)):
        c.put(*position, 21)
    for position, slot in (((18, 5, 82), 2), ((8, 5, 98), 3), ((32, 5, 84), 4),
                           ((60, 5, 93), 5), ((66, 9, 50), 1), ((80, 9, 26), 2), ((120, 9, 41), 3)):
        c.bubble(*position, slot)
    c.put(120, 15, 30, 6)
    c.trail(((10, 86), (12, 86), (12, 96)), 4, MARBLE)
    c.trail(((12, 86), (22, 86)), 4, MARBLE)
    c.trail(((58, 86), (66, 86), (66, 79)), 4, MARBLE)
    c.trail(((66, 77), (66, 70), (69, 70), (69, 67), (71, 67), (71, 64)), 8, MARBLE)
    c.trail(((71, 36), (71, 29), (77, 29), (77, 32), (83, 32)), 8, MARBLE)
    c.trail(((107, 32), (110, 32), (110, 38), (117, 38), (117, 36)), 8, SLATE)
    c.trail(((117, 34), (117, 30), (114, 30)), 14, SLATE)
    c.trail(((117, 30), (120, 30)), 14, SLATE)
    c.save(rebuild)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--rebuild', action='store_true')
    build(parser.parse_args().rebuild)
