#!/usr/bin/env python3
# Writes compendium/tests/made-up-cook-data.txt (python3 gen_made_up_cook_data.py > made-up-cook-data.txt): a small
# cook-data.txt with made-up names and numbers.
import struct
import sys
import zlib


def h(name):
    return '%08x' % zlib.crc32(name.encode())


def f(x):
    return '%08x' % struct.unpack('<I', struct.pack('<f', x))[0]


out = []
w = out.append
w('BOTW_COMPENDIUM_DATA 1')
w('# Made up for the host tests (compendium/tests/test_search_sale.cpp, test_reserve.cpp): no name or number here comes')
w('# from the game. Hashes are the CRC32 of the names (Python: zlib.crc32); floats are the hex of their 32 bits.')
w('# Two names are the ones the code looks for: Animal_Insect_F (the fairy, never cooked or sold) and Item_Ore_H (the')
w('# salt the sale puts in a pot of four).')
w('#')
w('# SYS fail tonic extract lifeMul failLifeMul failLife stoneLife critTime x1..x5 (price per item count) crit1..crit5')
w('SYS %s %s %s %s %s 2 1 120 %s %s %s %s %s 10 20 30 40 50' % (
    h('Dish_Dubious'), h('Dish_Tonic'), h('Part_Extract'), f(1.0), f(0.5),
    f(1.0), f(1.5), f(2.0), f(2.5), f(3.0)))
w('# EFFECT id boostTime max min multiplier ssa')
w('EFFECT 1 0 100 0 %s 8' % f(1.0))
w('EFFECT 2 0 20 1 %s 4' % f(4.0))
w('EFFECT 10 40 3 1 %s 1' % f(1.0))
w('EFFECT 12 40 3 1 %s 1' % f(1.0))
w('EFFECT 14 0 15 1 %s 2' % f(1.0))
w('EFFECTNAME 2 Golden')
w('EFFECTNAME 10 Strong')
w('EFFECTNAME 12 Quiet')
w('EFFECTNAME 14 Lively')

tags = ['CookEnemy', 'CookSpice', 'CookLowPrice', 'CookFailure', 'CookEMedicine', 'CookInsect', 'CookOre']
for t in tags:
    w('TAG %s %s' % (h(t), t))

w('# ACTOR hash name sell buy hp effectLevel effect spiceTime spiceHp spiceMaxHeart spiceStamina spiceCrit tags...')
actors = [
    # name, display, sell, buy, hp, level, effect, spiceTime, spiceHp, tags
    ('Dish_Plate', 'Plate', '-', '-', '-', '-', -1, '-', '-', []),
    ('Dish_Elixir', 'Elixir', '-', '-', '-', '-', -1, '-', '-', ['CookEMedicine']),
    ('Dish_Dubious', 'Dubious Dish', '-', '-', '-', '-', -1, '-', '-', ['CookFailure']),
    ('Dish_Rock', 'Rock Dish', '-', '-', '-', '-', -1, '-', '-', ['CookFailure']),
    ('Dish_Tonic', 'Tonic', '-', '-', '-', '-', -1, '-', '-', []),
    ('Fruit_Red', 'Red Fruit', 3, 10, 4, '-', -1, '-', '-', []),
    ('Fruit_Strong', 'Strong Fruit', 5, 20, 2, 1, 10, '-', '-', []),
    ('Root_Strong', 'Strong Root', 12, 40, 6, 2, 10, '-', '-', []),
    ('Fruit_Gold', 'Gold Fruit', 9, 30, '-', 1, 2, '-', '-', []),
    ('Herb_Big', 'Big Herb', 8, 30, 16, '-', -1, '-', '-', []),
    ('Herb_Quiet', 'Quiet Herb', 4, 15, 2, 1, 12, '-', '-', []),
    ('Herb_Energy', 'Energy Herb', 6, 20, '-', 2, 14, '-', '-', []),
    ('Nut_Spice', 'Spice Nut', 2, 8, '-', '-', -1, 60, '-', ['CookSpice']),
    ('Item_Ore_H', 'Salt', 2, 6, '-', '-', -1, '-', '-', ['CookSpice']),
    ('Grain_Low', 'Grain', 2, 6, '-', '-', -1, '-', '-', ['CookLowPrice']),
    ('Bug_Strong', 'Strong Bug', 6, 20, '-', 1, 10, '-', '-', ['CookInsect']),
    ('Bug_Gold', 'Gold Bug', 10, 30, '-', 1, 2, '-', '-', ['CookInsect']),
    ('Part_Horn', 'Horn', 7, 25, '-', '-', -1, 30, '-', ['CookEnemy']),
    ('Part_Fang', 'Fang', 15, 60, '-', '-', -1, 90, '-', ['CookEnemy']),
    ('Stone_Blue', 'Blue Stone', 40, 100, '-', '-', -1, '-', '-', ['CookOre']),
    ('Animal_Insect_F', 'Fairy', 1, 10, '-', '-', -1, '-', '-', []),
]
for name, display, sell, buy, hp, level, effect, stime, shp, t in actors:
    w('ACTOR %s %s %s %s %s %s %d %s %s - - - %d%s' % (
        h(name), name, sell, buy, hp, level, effect, stime, shp, len(t), ''.join(' ' + h(x) for x in t)))
    w('NAME %s %s' % (h(name), display))

foods = ['Fruit_Red', 'Fruit_Strong', 'Root_Strong', 'Fruit_Gold', 'Herb_Big', 'Herb_Quiet', 'Herb_Energy']
w('# RECIPE result hpBonus timeBonus actorSlots [n names...] tagSlots [n tags...], tried in order:')
w('# a critter and a monster part; a monster part or a critter with anything else; ore; any food.')
w('RECIPE %s - - 0 2 1 %s 1 %s' % (h('Dish_Elixir'), h('CookInsect'), h('CookEnemy')))
w('RECIPE %s - - 0 1 1 %s' % (h('Dish_Dubious'), h('CookEnemy')))
w('RECIPE %s - - 0 1 1 %s' % (h('Dish_Dubious'), h('CookInsect')))
w('RECIPE %s - - 0 1 1 %s' % (h('Dish_Rock'), h('CookOre')))
w('RECIPE %s - - 1 %d %s 0' % (h('Dish_Plate'), len(foods), ' '.join(h(x) for x in foods)))
w('# SINGLE result hpBonus timeBonus num [n names...] [n tags...]: one kind of food alone')
w('SINGLE %s - - 1 %d %s 0' % (h('Dish_Plate'), len(foods), ' '.join(h(x) for x in foods)))

w('# ARMOR hash name next star buy create series n [material count]...: the piece one star down comes first')
armor = [
    ('Armor_Hood_1', 'Armor_Hood_2', 1, 0, 0, 'Plain', []),
    ('Armor_Hood_2', 'Armor_Hood_3', 2, 0, 0, 'Plain', [('Armor_Hood_1', 1), ('Fruit_Red', 3)]),
    ('Armor_Hood_3', None, 3, 0, 0, 'Plain', [('Armor_Hood_2', 1), ('Part_Horn', 2), ('Fruit_Red', 2)]),
    ('Armor_Hood_1_B', 'Armor_Hood_2', 1, 0, 0, 'Plain', []),
    ('Armor_Belt_1', 'Armor_Belt_2', 1, 100, 0, 'Plain', []),
    ('Armor_Belt_2', 'Armor_Belt_3', 2, 0, 0, 'Plain', [('Armor_Belt_1', 1), ('Herb_Quiet', 1)]),
    ('Armor_Belt_3', None, 3, 0, 0, 'Plain', [('Armor_Belt_2', 1), ('Herb_Quiet', 2)]),
    ('Armor_Coat_1', 'Armor_Coat_2', 1, 300, 0, 'Plain', []),
    ('Armor_Coat_2', None, 2, 0, 0, 'Plain', [('Armor_Coat_1', 1), ('Herb_Big', 4)]),
    ('Armor_Mask_1', None, 1, 0, 50, 'Plain', [('Stone_Blue', 2)]),
    ('Armor_Boots_1', None, 1, 0, 0, 'Plain', []),
    ('Armor_Cap_1', 'Armor_Cap_2', 1, 0, 0, 'Amiibo_Test', []),
    ('Armor_Cap_2', None, 2, 0, 0, 'Amiibo_Test', [('Armor_Cap_1', 1), ('Fruit_Red', 9)]),
]
for name, nxt, star, buy, create, series, items in armor:
    w('ARMOR %s %s %s %d %d %d %s %d%s' % (
        h(name), name, h(nxt) if nxt else '-', star, buy, create, series, len(items),
        ''.join(' %s %d' % (h(i), n) for i, n in items)))
w('# SHOP hash buy|craft')
w('SHOP %s buy' % h('Armor_Belt_1'))
w('SHOP %s buy' % h('Armor_Coat_1'))
w('SHOP %s craft' % h('Armor_Mask_1'))
w('# CRAFT hash name price n [material count]...')
w('CRAFT %s Weapon_Blade_1 100 2 %s 1 %s 2' % (h('Weapon_Blade_1'), h('Stone_Blue'), h('Part_Fang')))
w('CRAFT %s Weapon_Bow_1 80 1 %s 1' % (h('Weapon_Bow_1'), h('Part_Horn')))
w('CRAFT %s Arrow_Pack 10 1 %s 1' % (h('Arrow_Pack'), h('Stone_Blue')))
w('# QUEST flag flagName item count|- title')
w('QUEST %s Quest_Fruit_Done %s 5 Fruit for the cook' % (h('Quest_Fruit_Done'), h('Fruit_Red')))
w('QUEST %s Quest_Fruit_Done %s - Fruit for the cook' % (h('Quest_Fruit_Done'), h('Herb_Big')))
w('QUEST %s Quest_Gem_Done %s 1 A stone for the smith' % (h('Quest_Gem_Done'), h('Stone_Blue')))
w('# LABEL hash text')
for name, label in [('Armor_Hood_1', 'Hood'), ('Armor_Hood_2', 'Hood'), ('Armor_Hood_3', 'Hood'),
                    ('Armor_Belt_1', 'Belt'), ('Armor_Belt_2', 'Belt'), ('Armor_Belt_3', 'Belt'),
                    ('Armor_Coat_1', 'Coat'), ('Armor_Coat_2', 'Coat'), ('Armor_Mask_1', 'Mask'),
                    ('Weapon_Blade_1', 'Blade')]:
    w('LABEL %s %s' % (h(name), label))
sys.stdout.write('\n'.join(out) + '\n')
