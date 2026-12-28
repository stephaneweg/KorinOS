"""palette.py -- les kits du jeu et ses couleurs : la nature remplace les couleurs du dragon de Donjon SARL (tools/grimoire/pack.py)."""
KIT = {'d': 'kk_dung', 'sk': 'kk_skel', 'kn': 'kk_knight', 'ma': 'kk_mage', 'ba': 'kk_barbarian', 'ra': 'kk_ranger', 'ro': 'kk_rogue', 't': 'kk_tool'}
# (haut, bas, 0 mat | 128 vitre | 255 lumiere) ; elles prennent la place de couleurs de base que ce jeu n'emploie pas
COLORS = {'foliage': ('7cc458', '2f7d48'), 'foliage2': ('9ad35a', '3f8f4a'), 'limeleaf': ('c3e06a', '6cae4a'), 'autumn': ('ffb648', 'd8662c'), 'autumn2': ('f58a3a', 'b8452c'), 'pine': ('4f9f6a', '1c5548'), 'pine2': ('62a878', '24604a'),
          'bark': ('8a5f42', '553626'), 'deadwood': ('9b8f86', '5f544f'), 'rock': ('b9bac6', '6f7288'), 'moss': ('9cc85a', '5a9244'), 'grassblade': ('a8d85c', '4f9a3a'), 'grassblade2': ('c8e070', '6aa844'), 'reed': ('b8c866', '6f8f48'),
          'thatch': ('f0d08a', 'b98a4a'), 'rooftile': ('d8694a', '94372f'), 'plaster': ('fff1d6', 'e2c79c'), 'plank': ('c99461', '9d6a40'), 'plank2': ('b9854f', '8a5a36'), 'dstone': ('8f8aa0', '5a566e'), 'dcap': ('4b475e', '2e2b3e'),
          'goblin': ('a6cf5c', '6d9b3c'), 'die': ('d8384c', '8f1d38'), 'flame': ('ffe27a', 'ff8a2a', 255), 'ember': ('ff9a4a', 'e8401e', 255)}
UNUSED = ('soilwet', 'wheat', 'corn', 'pumpkin', 'carrot', 'grape', 'mint', 'sky', 'lav', 'choco', 'terra', 'olive', 'coral', 'navy', 'rose', 'copper', 'neonr', 'neong', 'glassd')
