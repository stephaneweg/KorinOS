import json,struct,glob,os
from PIL import Image
X='/tmp/claude-0/s/062198136782/scratchpad/'; K=X+'m/kits/'
for d in os.listdir(X+'kits/x'):
    if not os.path.lexists(K+d): os.symlink(X+'kits/x/'+d,K+d)
for d in os.listdir(X+'k2/x'):
    if d.startswith('kenney') and not os.path.lexists(K+d): os.symlink(X+'k2/x/'+d,K+d)
for src,dst in (('KayKit_Restaurant_Bits_1.0_FREE','kk_rest'),('KayKit_Furniture_Bits_1.0_FREE','kk_furn')):
    o=K+dst+'/Models/GLB format/'; os.makedirs(o+'Textures',exist_ok=True); r=X+'k2/x/%s/%s/Assets/gltf/'%(src,src)
    Image.open(glob.glob(r+'*texture.png')[0]).convert('RGB').resize((512,512),0).save(o+'Textures/colormap.png')
    for f in glob.glob(r+'*.gltf'):
        j=json.load(open(f)); b=open(r+j['buffers'][0]['uri'],'rb').read(); del j['buffers'][0]['uri']; b+=b'\0'*(-len(b)%4); t=json.dumps(j).encode(); t+=b' '*(-len(t)%4)
        open(o+os.path.basename(f)[:-5]+'.glb','wb').write(struct.pack('<4sII',b'glTF',2,28+len(t)+len(b))+struct.pack('<I4s',len(t),b'JSON')+t+struct.pack('<I4s',len(b),b'BIN\0')+b)
