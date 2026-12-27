import os,sys,math,random
S='/tmp/claude-0/s/062198136782/scratchpad/m/'; os.environ['KENNEY_KITS']=S+'kits'; sys.path.insert(0,'/home/user/KorinOS/tools/korinville')
import meshlib,pakfile
meshlib.KIT.clear(); meshlib.KIT.update({'a':'kenney_mini-arcade','sh':'kenney_mini-shop_2.1','f':'kenney_food-kit','k':'kk_rest','u':'kk_furn','p':'kenney_mini-characters','r':'kenney_road-block-kit_2.0','car':'kenney_toy-car-kit'})
H=lambda a,b:(a,b)
# colonnes par paires : lignes 1..3 du colormap de mini-arcade
O,V,G,B=(2,2),(6,2),(1,2),(5,2)
pakfile.TINTS={'a':[]}; pakfile.RAWVAR={'a':2}
from meshlib import *
pal,nv=pakfile.layers(); print(LAYER,nv)
src=open("/home/user/KorinOS/tools/korinville/models.py").read(); import types; M0=types.ModuleType("M0"); i=src.index("ALL = []"); j=src.index("# --- enseignes"); M0.__dict__.update(__import__("glb").__dict__); exec(src[:j]+"\n"+src[src.index("def person("):src.index("for i, c in enumerate('abcdef'): person")],M0.__dict__)
M0.ALL.clear(); new=M0.new
sys.path.insert(0,S)
import mm
mm.go(new,M0)
pakfile.write(S+'m.pak',[m for m in M0.ALL if m.V],pal,{LAYER['a']})
