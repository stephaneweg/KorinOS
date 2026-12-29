"""palette.py -- les kits de « La Montagne de braise » et ses couleurs : la neige, la pierre des nains, le dragon (tools/grimoire/pack.py)."""
KIT = {'d': 'kk_dung', 'sk': 'kk_skel', 'kn': 'kk_knight', 'ma': 'kk_mage', 'ba': 'kk_barbarian', 'ra': 'kk_ranger', 'ro': 'kk_rogue', 't': 'kk_tool'}
# (haut, bas, 0 mat | 128 vitre | 255 lumiere)
COLORS = {'foliage': ('6fae7c', '2c6a58'), 'autumn2': ('f58a3a', 'b8452c'), 'pine': ('4c9474', '1b4c50'), 'pine2': ('5ea088', '235a58'), 'bark': ('8a5f42', '553626'), 'deadwood': ('9b8f86', '5f544f'), 'rock': ('b4bccf', '666f8c'), 'moss': ('9cc85a', '5a9244'),
          'grassblade': ('c9c58a', '8d8a5c'), 'thatch': ('f0d08a', 'b98a4a'), 'plaster': ('fff1d6', 'e2c79c'), 'plank': ('c99461', '9d6a40'), 'plank2': ('b9854f', '8a5a36'), 'dstone': ('8d8796', '55505f'), 'dcap': ('47424f', '2b2833'),
          'goblin': ('a6cf5c', '6d9b3c'), 'die': ('d8384c', '8f1d38'), 'flame': ('ffe27a', 'ff8a2a', 255), 'ember': ('ff9a4a', 'e8401e', 255), 'ice': ('d6f4ff', '7cc0e6'), 'crystal': ('d0fbff', '58c6f2', 255), 'rune': ('ffe9a0', 'ffb23c', 255),
          'dscale': ('d8503a', '7e1f2c'), 'dbelly': ('ffd58c', 'dd8f45'), 'dwing': ('ff9346', 'a8322c'), 'char': ('54434a', '2b2028')}
UNUSED = ('soilwet', 'wheat', 'corn', 'pumpkin', 'carrot', 'grape', 'mint', 'sky', 'lav', 'choco', 'terra', 'olive', 'coral', 'navy', 'rose', 'copper', 'neonr', 'neong', 'glassd')
# les noms de la foret du premier jeu, dont les outils de modelage servent ici aussi
ALIAS = {'foliage2': 'foliage', 'limeleaf': 'foliage', 'autumn': 'autumn2', 'grassblade2': 'grassblade', 'reed': 'thatch', 'rooftile': 'white'}
