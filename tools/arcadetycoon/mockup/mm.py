import math,random
from meshlib import *
FONT={'A':'01110100011111110001 10001','R':'','C':'','D':'','E':''}
GL={'A':['.##.','#..#','####','#..#','#..#'],'R':['###.','#..#','###.','#.#.','#..#'],'C':['.###','#...','#...','#...','.###'],'D':['###.','#..#','#..#','#..#','###.'],'E':['####','#...','###.','#...','####'],
'S':['.###','#...','.##.','...#','###.'],'N':['#..#','##.#','#.##','#..#','#..#'],'K':['#..#','#.#.','##..','#.#.','#..#'],'O':['.##.','#..#','#..#','#..#','.##.'],'P':['###.','#..#','###.','#...','#...'],'L':['#...','#...','#...','#...','####'],'Y':['#..#','#..#','.##.','.#..','.#..'],'I':['###.','.#..','.#..','.#..','###.'],'Z':['####','..#.','.#..','#...','####'],'T':['####','.#..','.#..','.#..','.#..'],'G':['.###','#...','#.##','#..#','.###'],'V':['#..#','#..#','#..#','.##.','.##.'],'B':['###.','#..#','###.','#..#','###.'],'X':['#..#','.##.','.##.','.##.','#..#']}
def text(m,s,x,y,z,h,c,d=.03):
    u=h/5; w=len(s)*5*u-u; x0=x-w/2
    for ch in s:
        g=GL[ch]
        for r in range(5):
            i=0
            while i<4:
                if g[r][i]=='#':
                    j=i
                    while j<4 and g[r][j]=='#': j+=1
                    m.box(x0+(i+j)/2*u,y+(4-r)*u,z,(j-i)*u,u,d,c,0); i=j
                else: i+=1
        x0+=5*u
def quad(m,x,y,z,w,h,c,tilt=0):
    """rectangle face a +z"""
    a=math.radians(tilt); s,k=math.sin(a),math.cos(a); m.faces([[(x-w/2,y,z),(x+w/2,y,z),(x+w/2,y+h*k,z-h*s),(x-w/2,y+h*k,z-h*s)]],c)
def bear(m,x,y,z,s,c,c2='cream'):
    m.push((x,y,z),s=s); m.sphere(0,.2,0,.2,c,10); m.sphere(0,.48,.02,.17,c,10); m.sphere(0,.44,.16,.07,c2,7); m.sphere(0,.47,.225,.025,'black',5); m.sphere(0,.2,.1,.13,c2,8)
    for a in(-1,1): m.sphere(a*.13,.62,0,.06,c,7); m.sphere(a*.2,.27,.08,.075,c,7); m.sphere(a*.12,.06,.17,.09,c,7); m.sphere(a*.065,.52,.165,.02,'black',5)
    m.pop()
def screen(m,x,y,z,w,h,kind,tilt=0):
    m.push((x,y,z),rx=-tilt); quad(m,0,0,0,w,h,'night'); R=random.Random(kind); e=.004
    pal=['neonb','neonp','neony','neong','neonr']
    if kind%5==0:  # route
        quad(m,0,h*.5,e,w,h*.5,'neonb'); quad(m,0,0,e,w,h*.5,'leaf'); m.faces([[(-w*.42,0,2*e),(w*.42,0,2*e),(w*.05,h*.5,2*e),(-w*.05,h*.5,2*e)]],'dark'); quad(m,0,h*.06,3*e,w*.16,h*.14,'neonr'); quad(m,-w*.2,h*.7,2*e,w*.2,h*.1,'white'); m.faces([[(-w*.02,0,3*e),(w*.02,0,3*e),(0,h*.5,3*e)]],'neony')
    elif kind%5==1:  # envahisseurs
        for i in range(5):
            for j in range(3): quad(m,(i-2)*w*.17,h*(.5+j*.15),e,w*.1,h*.08,pal[j+1])
        quad(m,-w*.1,h*.08,e,w*.14,h*.07,'neonb'); quad(m,-w*.1,h*.24,e,w*.02,h*.12,'white')
    elif kind%5==2:  # blocs
        for i in range(8):
            for j in range(1+R.randint(0,4)): quad(m,(i-3.5)*w*.11,h*(.03+j*.105),e,w*.1,h*.095,pal[R.randint(0,4)])
        quad(m,w*.05,h*.72,e,w*.32,h*.1,'neony'); quad(m,w*.05,h*.82,e,w*.1,h*.1,'neony')
    elif kind%5==3:  # duel
        quad(m,0,0,e,w,h*.2,'neonp'); quad(m,0,h*.2,e,w,h*.8,'purple'); quad(m,-w*.22,h*.18,2*e,w*.14,h*.4,'neony'); quad(m,w*.22,h*.18,2*e,w*.14,h*.36,'neonr'); quad(m,0,h*.44,2*e,w*.2,h*.06,'white'); quad(m,-w*.24,h*.86,2*e,w*.4,h*.06,'neong'); quad(m,w*.2,h*.86,2*e,w*.3,h*.06,'neong')
    else:  # labyrinthe
        for j in range(4): quad(m,0,h*(.1+j*.25),e,w*.8,h*.03,'neonb')
        for i in range(7): quad(m,(i-3)*w*.11,h*.21,e,w*.03,h*.03,'white')
        quad(m,-w*.2,h*.42,e,w*.12,h*.12,'neony'); quad(m,w*.15,h*.66,e,w*.12,h*.12,'neonr'); quad(m,w*.3,h*.17,e,w*.12,h*.12,'neonp')
    m.pop()
def cab(new,n,c1,c2,k):
    m=new(n); P=[(-.27,0),(.27,0),(.27,.34),(.33,.37),(.33,.43),(.13,.49),(.05,.80),(.17,.86),(.17,1.0),(-.21,1.0),(-.27,.9)]
    for x in(-.215,.215):   # les flancs profiles
        m.push((x,0,0),ry=90); 
        F=[(a,b) for a,b in P]
        import numpy as np
        w=.022
        tri=[(0,1,2,10),(2,3,4,5),(10,2,5,6),(10,6,7,9),(7,8,9)]
        q=[]
        for t in tri:
            q.append([(-F[i][0],F[i][1],w) for i in t][::-1]); q.append([(-F[i][0],F[i][1],-w) for i in t])
        for i in range(len(F)):
            a,b=F[i],F[(i+1)%len(F)]; q.append([(-a[0],a[1],-w),(-a[0],a[1],w),(-b[0],b[1],w),(-b[0],b[1],-w)][::-1])
        m.faces(q,c1); m.pop()
    m.box(0,.02,-.02,.41,.33,.5,c2,0); m.box(0,.34,-.0,.41,.1,.56,'black',.01); m.box(0,.44,-.1,.41,.46,.3,'black',0); m.box(0,.86,-.03,.41,.13,.36,c2,0)
    m.push((0,.875,.155)); quad(m,0,0,0,.39,.11,'neony' if k%2 else 'neonp'); quad(m,0,.03,.004,.26,.045,'red' if k%2 else 'white'); m.pop()
    screen(m,0,.475,.115,.36,.34,k,14)
    m.push((0,.442,.2),rx=17)
    m.box(0,-.012,0,.4,.02,.2,c2,.004); m.cyl(-.1,0,.01,.012,.06,'silver',seg=6); m.sphere(-.1,.07,.01,.028,'red',8)
    for i,c in enumerate(('yellow','cyan','lime','red')): m.cyl(.03+.055*(i%2)+.02*(i//2),.006,-.025+.055*(i//2),.019,.014,c,seg=8)
    m.pop()
    for x in(-.07,.07): m.box(x,.12,.235,.08,.12,.012,'dark',.004); m.box(x,.2,.243,.02,.02,.01,'neonr',0)
    quad(m,0,.27,.232,.3,.05,'neony')
    return m
def go(new,M0):
    K=lambda n,k,s,src=None,**kw:(lambda m:m.kit(k,src or n,(0,0,0),s,**kw))(new(n if src is None else n))
    for i,(a,b) in enumerate([('blue','navy'),('red','dark'),('yellow','orange'),('purple','navy'),('teal','dark'),('orange','brick'),('pink','purple'),('green','dark')]): cab(new,'cab%d'%i,a,b,i)
    for n in('air-hockey','basketball-game','claw-machine','dance-machine','gambling-machine','pinball','prize-wheel','ticket-machine','vending-machine','prizes','cash-register'):
        m=new('a_'+n[:20]); m.kit('a',n)
    m=new('a_gacha'); m.kit('sh','gacha-machine'); m=new('truck'); m.kit('sh','hand-truck'); m=new('boxes'); m.kit('sh','shelf-boxes'); m=new('selfcash'); m.kit('sh','cash-register-self')
    # sols
    for v in range(6):
        m=new('carpet%d'%v,ao=0); m.box(0,-.1,0,1,.1,1,'night',0); R=random.Random(v+4)
        for i in range(9):
            x,z=R.uniform(-.4,.4),R.uniform(-.4,.4); c=R.choice(['purple','teal','pink','blue','coral','purple','navy','orange']); a=R.uniform(0,360); r=R.uniform(.09,.2); t=.017; m.push((x,.003+i*.0004,z),ry=a)
            if i%3==0: q=[[(r*math.cos(b),0,r*math.sin(b)),((r-2*t)*math.cos(b),0,(r-2*t)*math.sin(b)),((r-2*t)*math.cos(b+.5),0,(r-2*t)*math.sin(b+.5)),(r*math.cos(b+.5),0,r*math.sin(b+.5))][::1] for b in [k*.5 for k in range(7)]]
            elif i%3==1: q=[[(0,0,-r*.6),(-r*.5,0,r*.4),(r*.5,0,r*.4)]]
            else: q=[[(k*r*.5-r,0,(k%2)*.05-t),(k*r*.5-r,0,(k%2)*.05+t),((k+1)*r*.5-r,0,((k+1)%2)*.05+t),((k+1)*r*.5-r,0,((k+1)%2)*.05-t)] for k in range(4)]
            import numpy as np
            q=[f if np.cross(np.array(f[1])-f[0],np.array(f[2])-f[0])[1]>0 else f[::-1] for f in q]
            m.faces(q,c); m.pop()
    m=new('tileA',ao=0); [m.box((i-.5)*.5,-.1,(j-.5)*.5,.5,.1,.5,'white' if (i+j)%2 else 'black',0) for i in(0,1) for j in(0,1)]
    m=new('concrete',ao=0); m.box(0,-.1,0,.985,.1,.985,'grey',0); m.box(0,-.11,0,1,.1,1,'slate',0)
    m=new('parquet',ao=0); [m.box((i-1.5)*.25,-.1,0,.243,.1,1,'wood' if i%2 else 'sand',0) for i in range(4)]
    m=new('path',ao=0); m.box(0,-.1,0,.98,.11,.98,'stone',.01)
    # murs : le long de x, face a +z ; w1 : grande salle, w2 atelier, w3 snack, w4 bureau
    for n,c,t,l1,l2 in(('w1','navy','purple','neonp','neonb'),('w2','slate','grey',None,None),('w3','coral','cream','neony',None),('w4','teal','ivory',None,None)):
        for suf,h in(('',1.5),('l',.95)):
            m=new(n+suf); m.box(0,0,-.06,1,.45,.12,c,0); m.box(0,.45,-.06,1,h-.45,.12,t,0); m.box(0,h,-.06,1.0,.05,.16,'dark',0); m.box(0,0,.006,1,.06,.012,'dark',0)
            if l1: m.box(0,h-.14,.012,1,.03,.024,l1,0)
            if l2: m.box(0,h-.24,.012,1,.03,.024,l2,0)
            if n=='w3': m.box(0,.44,.012,1,.035,.024,'red',0)
    m=new('wdoor'); [m.box(x,0,-.06,.1,.95,.12,'dark',.01) for x in(-.45,.45)]; m.box(0,.9,-.06,1,.1,.12,'dark',.01)
    m=new('front'); m.box(0,0,0,1,.16,.1,'brick',0); m.box(0,.16,0,1,.02,.12,'dark',0); m.box(0,.44,0,1,.03,.07,'dark',0); [m.box(x,.17,0,.03,.28,.06,'dark',0) for x in(-.485,.0,.485)]
    m=new('pillar'); m.box(0,0,0,.3,1.05,.3,'brick',.02); m.box(0,1.05,0,.36,.07,.36,'cream',.02)
    m=new('gate'); m.box(0,.86,0,2.5,.5,.16,'navy',.05); m.box(0,.84,.09,2.44,.025,.02,'neonp',0); m.box(0,1.35,.06,2.44,.025,.05,'neonb',0); text(m,'ARCADE',0,.95,.1,.32,'neony'); [m.box(x,0,0,.05,.86,.06,'silver',.01) for x in(-.62,0,.62)]
    for n,t,c in(('neon1','PLAY','neonp'),('neon2','SNACK','neonr'),('neon3','PRIZES','neony'),('neon4','PIZZA','neong')): m=new(n,ao=0); text(m,t,0,0,.03,.26,c,.025)
    for i in range(4): m=new('poster%d'%i,ao=0); m.box(0,0,.012,.44,.56,.02,'dark',0); screen(m,0,.02,.026,.4,.52,i)
    # course
    m=new('racer'); m.box(0,0,.05,.62,.09,1.25,'dark',.02); m.box(0,.09,-.4,.6,.42,.34,'red',.03); m.box(0,.5,-.5,.78,.62,.09,'black',.02); screen(m,0,.55,-.45,.7,.5,0); m.box(0,1.12,-.47,.78,.13,.14,'red',.02); quad(m,0,1.14,-.395,.6,.09,'neony'); m.push((0,.55,-.2),rx=60); m.torus(0,0,0,.12,.022,'black','y',16,6); m.box(0,-.01,0,.2,.02,.05,'silver',.004); m.pop(); m.tube([(0,.45,-.3),(0,.55,-.2)],.03,'dark')
    m.box(0,.1,.3,.36,.13,.36,'red',.04); m.push((0,.2,.47),rx=12); m.box(0,0,0,.36,.45,.1,'red',.04); m.box(0,.42,0,.22,.14,.1,'white',.03); m.pop(); m.box(-.18,.2,.3,.06,.08,.34,'black',.02); m.box(.18,.2,.3,.06,.08,.34,'black',.02)
    m=new('racer2'); 
    # skee-ball
    for n,c in(('skee','purple'),('skee2','red')):
        m=new(n); m.box(0,0,.35,.52,.3,1.3,c,.02); m.box(0,.3,.35,.36,.02,1.26,'wood',0); [m.box(x,.3,.35,.05,.07,1.3,'yellow',.01) for x in(-.23,.23)]; m.box(0,0,-.45,.56,1.05,.32,c,.03); m.push((0,.36,-.28),rx=-28); m.box(0,0,0,.44,.56,.03,'cream',.01)
        for y,r in((.12,.1),(.26,.075),(.4,.05)): m.torus(0,y,.03,r,.014,'red','z',16,5); m.faces([[(r*.9*math.cos(a*.5236),y+r*.9*math.sin(a*.5236),.024) for a in range(12)]],'black')
        m.pop(); m.box(0,1.05,-.42,.6,.24,.14,'dark',.03); quad(m,0,1.09,-.345,.5,.15,'neony'); quad(m,0,1.13,-.34,.3,.07,'neonr'); m.sphere(.05,.35,.75,.04,'ivory',8)
    # gradins de lots
    m=new('prizeshelf'); m.box(0,0,-.1,1,.1,.3,'darkwood',.01); [m.box(0,y,-.1,1,.04,.3,'wood',.01) for y in(.45,.8,1.13)]; m.box(0,.1,-.24,1,1.07,.03,'purple',0); cs=['choco','pink','sky','gold','mint','lav','rose','coral']; i=0
    for y in(.1,.49,.84,1.17):
        for x in(-.36,-.12,.12,.36): bear(m,x,y,-.08,.42,cs[(i*3+i//4)%8]); i+=1
    m=new('counter'); m.box(0,0,0,1,.36,.42,'wood',.01); m.box(0,.36,0,1.02,.05,.46,'cream',.01); m.box(0,.06,.215,.92,.24,.012,'glass',0); [m.sphere(x,.45,.05,.04,c,7) for x,c in((-.3,'red'),(-.1,'yellow'),(.2,'cyan'))]
    m=new('counter2'); m.box(0,0,0,1,.4,.45,'red',.01); m.box(0,.4,0,1.02,.045,.5,'silver',.01); m.box(0,.16,.23,1,.03,.012,'white',0); m.box(0,.24,.23,1,.03,.012,'white',0)
    m=new('popcorn'); m.box(0,0,0,.4,.38,.34,'red',.02); m.box(0,.38,0,.36,.3,.3,'glass',.01); m.box(0,.38,0,.34,.14,.28,'corn',.03); m.box(0,.68,0,.42,.1,.36,'red',.03); quad(m,0,.7,.185,.3,.06,'neony')
    m=new('booth'); m.box(0,0,0,.95,.24,.4,'red',.03); m.box(0,.2,-.17,.95,.42,.1,'red',.04); m.box(0,.6,-.17,.95,.03,.12,'cream',.01)
    m=new('menuboard',ao=0); m.box(0,0,.02,1,.36,.04,'black',.01)
    for i in range(3): quad(m,(i-1)*.32,.03,.045,.29,.3,['neony','coral','cream'][i]); quad(m,(i-1)*.32,.18,.05,.2,.11,['red','white','orange'][i]); quad(m,(i-1)*.32,.07,.05,.2,.03,'dark'); 
    for n,c in(('tab','table_round_A_small'),('tabd','table_round_A_small_decorated')): m=new(n); m.kit('k',c,(0,0,0),.4)
    for n,c,s in(('stool','chair_stool',.4),('chair','chair_A',.42),('kcount','kitchencounter_straight_A_decorated',.45),('ksink','kitchencounter_sink',.45),('kstove','stove_multi_decorated',.45),('koven','oven',.45),('kfridge','fridge_A',.45),('khood','extractorhood',.45),('crateb','crate_buns',.42),('cratet','crate_tomatoes',.42)): m=new(n); m.kit('k',c,(0,0,0),s)
    m=new('burger'); m.kit('f','burger-cheese-double',(0,0,0),.8); m=new('fries'); m.kit('f','fries',(0,0,0),.6); m=new('soda'); m.kit('f','soda',(0,0,0),.6)
    for n,c,s in(('plantA','cactus_medium_A',.5),('sofa','couch_pillows',.42),('rug','rug_oval_A',.45),('lamp','lamp_standing',.42),('ushelf','shelf_B_large_decorated',.45)): m=new(n); m.kit('u',c,(0,0,0),s)
    # atelier et bureaux
    m=new('bench'); m.box(0,.36,0,1.4,.06,.5,'wood',.01); [m.box(x,0,z,.06,.36,.06,'dark',0) for x in(-.64,.64) for z in(-.2,.2)]; m.box(0,.08,0,1.3,.03,.44,'slate',0); m.box(-.4,.42,0,.34,.24,.2,'dark',.02); screen(m,-.4,.45,.105,.28,.18,2); m.box(.1,.42,.05,.2,.03,.16,'green',0); m.box(.1,.45,.05,.05,.02,.05,'black',0); m.box(.48,.42,-.05,.26,.12,.18,'red',.02); m.tube([(.25,.44,.1),(.3,.44,-.1)],.012,'yellow',5); m.cyl(-.08,.42,-.1,.04,.09,'blue',seg=8)
    m=new('pegboard',ao=.2); m.box(0,0,.015,1.2,.5,.03,'wood',0); [m.box(-.5+i*.14,.12+(i%3)*.05,.04,.03,.24,.02,c,0) for i,c in enumerate(['red','silver','yellow','silver','blue','silver','orange','silver'])]
    m=new('rack'); [m.box(x,0,z,.04,1.0,.04,'orange',0) for x in(-.5,.5) for z in(-.16,.16)]; R=random.Random(3)
    for y in(.12,.44,.76): m.box(0,y,0,1.04,.03,.36,'slate',0); [m.box(-.36+i*.24,y+.03,0,R.uniform(.15,.21),R.uniform(.12,.22),.25,R.choice(['wood','sand','blue','wood','teal']),.01) for i in range(4)]
    m=new('kitcab'); m.box(0,.02,-.02,.41,.9,.42,'wood',0); m.box(0,.45,.2,.36,.34,.02,'black',0); m.box(0,.1,.2,.32,.25,.02,'dark',0); [m.box(x,0,0,.03,1.0,.5,'sand',0) for x in(-.21,.21)]; m.tube([(-.1,.2,.22),(0,.12,.28),(.1,.22,.22)],.01,'red',5); m.tube([(-.05,.25,.22),(.03,.1,.3),(.12,.28,.22)],.01,'yellow',5)
    m=new('desk'); m.box(0,.36,0,1.1,.05,.5,'white',.01); [m.box(x,0,0,.05,.36,.44,'slate',0) for x in(-.5,.5)]
    for x,k in((-.22,3),(.24,1)): m.box(x,.41,-.14,.12,.02,.1,'dark',0); m.box(x,.43,-.16,.03,.08,.02,'dark',0); m.box(x,.47,-.15,.42,.28,.03,'black',.01); screen(m,x,.485,-.132,.38,.25,k)
    m.box(0,.41,.08,.32,.015,.11,'silver',0); m.cyl(.44,.41,.08,.03,.06,'coral',seg=8)
    m=new('whiteboard',ao=.2); m.box(0,0,.015,1.2,.62,.03,'white',0); [quad(m,-.45+i*.2,.1+(i%2)*.25,.034,.14,.13,c) for i,c in enumerate(['yellow','pink','cyan','lime','orange'])]
    m=new('ochair'); m.cyl(0,0,0,.13,.03,'black',seg=8); m.cyl(0,.03,0,.02,.2,'silver',seg=6); m.box(0,.22,0,.27,.06,.27,'blue',.03); m.box(0,.3,-.13,.26,.3,.05,'blue',.03)
    m=new('bin'); m.cyl(0,0,0,.1,.3,'silver',.12,10); m.cyl(0,.3,0,.13,.03,'dark',seg=10)
    m=new('bush'); [M0.bush(m,x,0,.2) for x in(-.3,.05,.3)]
    m=new('tree'); m.kit('r','tree',(0,0,0),2.0); m=new('car'); m.kit('car','vehicle-suv',(0,0,0),1.1)
    for i,c in enumerate('abcdef'): M0.person('girl_'+c,'character-female-'+c,.95)
    for i,c in enumerate('abcdef'): M0.person('man_'+c,'character-male-'+c,.95)
    M0.person('worker','character-worker',.95)
    m=new('coin',ao=.2); m.push((0,.5,0),rx=90); m.cyl(0,-.06,0,.45,.12,'gold',seg=24,base=True); m.cyl(0,.06,0,.34,.02,'orange',seg=24); m.pop(); m.extrude(M0.starpts(5,.26,.12),.05,'gold',(0,.5,.1))
    m=new('tick',ao=.2); m.push((0,.5,0),rz=25); m.box(0,-.22,0,.9,.44,.08,'orange',.03); m.box(0,-.16,.03,.6,.32,.04,'yellow',.01); m.extrude(M0.starpts(5,.13,.06),.04,'red',(0,0,.09)); m.pop()
    m=new('face',ao=.2); m.sphere(0,.5,0,.42,'yellow',22); [m.sphere(x,.6,.36,.055,'black',8) for x in(-.14,.14)]; m.tube([(.22*math.cos(a),.46+.2*math.sin(a),.385) for a in [math.pi+math.pi*k/8 for k in range(9)]],.03,'black',6)
    m=new('star',ao=.2); m.push((0,.5,0)); m.extrude(M0.starpts(5,.48,.23),.2,'gold',bevel=.06); m.pop()
    m=new('wrench',ao=.2); m.push((0,.5,0),rz=-40); m.box(0,-.4,0,.14,.6,.1,'silver',.03); m.torus(0,.3,0,.15,.07,'silver','z',14,6,-50,230); m.pop()
    m=new('bulb',ao=.2); m.sphere(0,.6,0,.3,'yellow',16); m.cyl(0,.16,0,.13,.2,'silver',.15,12); m.cyl(0,.1,0,.08,.06,'dark',seg=10)
    for q in M0.ALL:
        if q.name.startswith(('girl','man','worker')): q.piv[1:5,3]=0
