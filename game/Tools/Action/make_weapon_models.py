"""The spear, greatsword, musket and fire staff: mesh, baked textures (BC, ORM, N) and FBX, into Saved/ActionArt.
Run: blender -b --factory-startup -P Tools/Action/make_weapon_models.py -- spear|greatsword|musket|firestaff"""
import bpy,bmesh,math,sys,os
from mathutils import Vector as V
OUT=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..','Saved','ActionArt','').replace(os.sep,'/'); os.makedirs(OUT,exist_ok=True)
which=sys.argv[sys.argv.index('--')+1]
bpy.ops.wm.read_homefile(use_empty=True); sc=bpy.context.scene
MATS=['steel','dark','brass','wood','leather']+(['ruby'] if sys.argv[-1]=='firestaff' else [])
bm=bmesh.new()
# Local frame: e = the edge / right side, u = up / flat, z = along the weapon. Mapped to the mesh at the end.
def skin(rings,mat,cap=True,smooth=True):
    vs=[[bm.verts.new(p) for p in r] for r in rings]; n=len(vs[0])
    for a,b in zip(vs,vs[1:]):
        for i in range(n):
            f=bm.faces.new((a[i],a[(i+1)%n],b[(i+1)%n],b[i])); f.material_index=MATS.index(mat); f.smooth=smooth
    if cap:
        for r in (vs[0],vs[-1]):
            f=bm.faces.new(r); f.material_index=MATS.index(mat); f.smooth=False
def lathe(prof,mat,n=14,c=(0,0),sx=1,sy=1,smooth=True):
    skin([[(c[0]+sx*r*math.cos(2*math.pi*i/n+.2),c[1]+sy*r*math.sin(2*math.pi*i/n+.2),z) for i in range(n)] for z,r in prof],mat,True,smooth)
def tube(path,rad,mat,n=8):
    rings=[]
    for k,p in enumerate(path):
        p=V(p); d=(V(path[min(k+1,len(path)-1)])-V(path[max(k-1,0)])).normalized(); a=d.cross(V((1,0,0) if abs(d.x)<.9 else (0,1,0))).normalized(); b=d.cross(a)
        r=rad[k] if isinstance(rad,(list,tuple)) else rad
        rings.append([p+a*r*math.cos(2*math.pi*i/n)+b*r*math.sin(2*math.pi*i/n) for i in range(n)])
    skin(rings,mat)
def box(c,s,mat,bev=.25):
    # A block with cut corners along z, slightly smaller at the ends.
    x,y,z=[v/2 for v in s]; b=min(bev,x*.6,y*.6)
    def ring(zz,k,b=b): X,Y=x-k,y-k; b=min(b,X*.6,Y*.6); return [(c[0]+p,c[1]+q,c[2]+zz) for p,q in((X-b,-Y),(X,-Y+b),(X,Y-b),(X-b,Y),(-X+b,Y),(-X,Y-b),(-X,-Y+b),(-X+b,-Y))]
    skin([ring(-z,b),ring(-z+b,0),ring(z-b,0),ring(z,b)],mat,smooth=False)
def wrap(z0,z1,r,mat,pitch=1.5,sx=1,sy=1,amp=.16,n=14):
    prof=[(z0,r-.2)]; k=int((z1-z0)/pitch)
    for i in range(k): a=z0+(z1-z0)*i/k; h=(z1-z0)/k; prof+=[(a+h*.12,r+amp*.2),(a+h*.5,r+amp),(a+h*.88,r+amp*.2)]
    lathe(prof+[(z1,r-.2)],mat,n,sx=sx,sy=sy)
def blade(secs,mat='steel'):
    # secs: z, half width, half thickness, fuller depth
    skin([[(w*a,t*b*(1-(f if abs(a)<.01 else 0)),z) for a,b in((1,.06),(.62,1),(.22,1),(0,1),(-.22,1),(-.62,1),(-1,.06),(-1,-.06),(-.62,-1),(-.22,-1),(0,-1),(.22,-1),(.62,-1),(1,-.06))] for z,w,t,f in secs],mat,smooth=False)
if which=='greatsword':
    # pommel, grip, guard, ricasso with its lugs, blade
    lathe([(-36.5,.8),(-36,1.7),(-35,2.6),(-33,3.3),(-31,3.1),(-29.6,2.0),(-29,1.6)],'brass',16,sy=.8)
    lathe([(-33.6,3.5),(-32.6,3.6),(-31.8,3.5)],'dark',16,sy=.82)
    wrap(-29,-14,1.55,'leather',sy=.85); wrap(-12.6,3.2,1.6,'leather',sy=.85)
    for z in(-29,-13.3,3.4): lathe([(z-.7,1.7),(z-.4,2.05),(z+.4,2.05),(z+.7,1.7)],'brass',14,sy=.88)
    g=[]
    for x,hz,hy,dz in((-17.5,2.4,1.4,2.6),(-15.5,2.7,1.5,2.1),(-14.6,1.5,1.05,1.7),(-9,1.35,1.0,.8),(-4,1.8,1.35,.1),(-2.6,2.6,1.9,0),(2.6,2.6,1.9,0),(4,1.8,1.35,.1),(9,1.35,1.0,.8),(14.6,1.5,1.05,1.7),(15.5,2.7,1.5,2.1),(17.5,2.4,1.4,2.6)):
        g.append([(x,hy*b,6+dz+hz*a) for a,b in((1,.45),(.45,1),(-.45,1),(-1,.45),(-1,-.45),(-.45,-1),(.45,-1),(1,-.45))])
    skin(g[2:10],'dark',smooth=False); skin(g[:2]+[[(-14.4,p[1],p[2]) for p in g[1]]],'brass',smooth=False); skin([[(14.4,p[1],p[2]) for p in g[10]]]+g[10:],'brass',smooth=False)
    for s in(1,-1): lathe([(0,0)],'brass') if False else box((0,s*1.75,6),(3.6,.9,3.6),'brass',.5)
    blade([(7,2.5,.95,0),(20,2.4,.95,0),(21,2.6,.95,0),(22.5,5.4,.6,0),(23.5,5.8,.45,0),(25.5,3.9,.85,.2),(27,3.75,.85,.5),(60,3.55,.8,.5),(86,3.3,.75,.5),(92,3.2,.72,.05),(108,2.6,.6,0),(116,1.5,.42,0),(121,.12,.1,0)])
    E,U=(.89,.45),(.45,-.89)   # the edge along the knuckles: it leads the cut
elif which=='firestaff':
    # a dark shaft with a fluted head of curling brass prongs round a red crystal, after the user's own picture
    lathe([(-88,.3),(-86,1.2),(-82,1.9),(-80.5,2.1),(-79,1.8)],'brass',14)
    lathe([(-80,1.5),(-50,1.55),(0,1.6),(50,1.55),(82,1.7)],'wood',14)
    for z in(-74,-24,30,72): lathe([(z-1.6,1.6),(z-1.1,2.05),(z+1.1,2.05),(z+1.6,1.6)],'brass',14)
    wrap(-22,28,1.75,'leather',1.9,amp=.14); wrap(32,46,1.7,'leather',1.9,amp=.12)
    lathe([(76,1.7),(77,2.5),(79,2.8),(81,2.2),(85,1.9),(88,2.5),(90,3.3),(92,3.0),(93.5,1.6)],'brass',16)
    # the small stone on the socket
    lathe([(-.9,.1),(0,1.0),(.9,.1)],'ruby',4) if False else box((0,2.9,90),(1.7,1.6,2.6),'ruby',.6); box((0,-2.9,90),(1.7,1.6,2.6),'ruby',.6)
    for s in(1,-1):
        tube([(s*2.2,0,89),(s*6.0,0,91.5),(s*8.6,0,96.5),(s*8.4,0,102.5),(s*5.9,0,107.5),(s*6.2,0,112.5),(s*8.8,0,117.5)],[1.5,1.45,1.35,1.2,1.0,.8,.1],'brass',8)
        tube([(s*7.4,0,94),(s*11.2,0,95.6),(s*13.4,0,99.5),(s*13.0,0,103.2)],[1.1,.95,.7,.1],'brass',8)
        tube([(s*8.5,0,101),(s*11.2,0,104.6),(s*11.6,0,109)],[.9,.65,.1],'brass',8)
        tube([(s*3.6,0,90.4),(s*7.0,0,87.6),(s*8.8,0,83.6)],[1.0,.75,.1],'brass',8)
        tube([(0,s*2.0,89.5),(0,s*4.6,92),(0,s*5.2,97),(0,s*3.9,101.5)],[1.1,1.0,.8,.1],'brass',8)
    skin([[(r*math.cos(math.pi*i/3+.52),.8*r*math.sin(math.pi*i/3+.52),z) for i in range(6)] for z,r in((92.6,.2),(98,3.5),(103.5,3.9),(114.5,.15))],'ruby',smooth=False)
    E,U=(-.45,.89),(.89,.45)
elif which=='spear':
    lathe([(-94,.15),(-90,1.0),(-86,1.75),(-84.8,2.0),(-83.5,2.0),(-83,1.75)],'steel',14)
    lathe([(-84,1.55),(-60,1.6),(0,1.6),(60,1.55),(79,1.5)],'wood',14)
    for z in(-80,-24,33,66): lathe([(z-1.6,1.6),(z-1.2,2.0),(z+1.2,2.0),(z+1.6,1.6)],'brass',14)
    wrap(-22,31,1.75,'leather',1.9,amp=.14)
    lathe([(74,1.6),(74.6,2.3),(76,2.5),(77.4,2.2),(82,1.9),(86,2.1),(87,2.4),(88.4,2.3),(89,1.6)],'brass',16)
    for s in(1,-1): tube([(s*1.0,0,87.5),(s*3.2,0,87.9),(s*5.2,0,89.4),(s*6.2,0,92.4)],[.9,.8,.6,.12],'steel',8)
    # leaf head with a raised middle rib
    def leaf(z,w,t): return [(w*a,t*b,z) for a,b in((1,.08),(.3,.5),(.12,1),(-.12,1),(-.3,.5),(-1,.08),(-1,-.08),(-.3,-.5),(-.12,-1),(.12,-1),(.3,-.5),(1,-.08))]
    skin([leaf(*a) for a in((88,1.7,1.5),(91,2.0,1.4),(94,3.6,1.25),(97,4.7,1.2),(100,4.9,1.15),(106,4.1,1.0),(114,2.5,.8),(120,1.1,.5),(123.5,.1,.1))],'steel',smooth=False)
    E,U=(-.45,.89),(.89,.45)
else:
    # e = his right side, u = up. The stock: one loft from butt to fore-end.
    st=[]
    for z,d,h,w in((-35,-7.4,6.2,2.0),(-34,-7.4,6.5,2.5),(-27,-6.4,5.9,2.6),(-18,-4.4,4.7,2.4),(-10,-1.8,3.0,2.05),(-4,-.3,2.3,1.85),(2,.3,2.4,1.9),(7,.6,3.0,2.4),(12,.5,3.2,2.6),(24,.6,2.9,2.4),(32,.9,2.5,2.1),(60,1.3,2.0,1.85),(84,1.5,1.7,1.65),(86,1.5,1.4,1.4)):
        st.append([(w*math.copysign(abs(math.cos(a))**.8,math.cos(a)),d+h*math.copysign(abs(math.sin(a))**.9,math.sin(a)),z) for a in [2*math.pi*(i+.5)/14 for i in range(14)]])
    skin(st,'wood')
    skin([[(p[0]*1.06,p[1]*1.03+.2,z) for p in st[1]] for z in(-36,-35.6,-33.4)],'brass')
    lathe([(9,1.7),(9.6,2.0),(40,1.75),(75,1.5),(99,1.4),(99.5,1.65),(102.5,1.7),(103,1.3)],'steel',8,c=(0,3.0),smooth=False)
    lathe([(102.9,.8),(103.05,.8)],'dark',10,c=(0,3.0))
    for z,r in((36,2.75),(58,2.5),(80,2.3)): lathe([(z-1.5,r-.2),(z-1.1,r),(z+1.1,r),(z+1.5,r-.2)],'brass',16,c=(0,1.9),sy=1.22)
    tube([(0,-1.0,33),(0,-.8,60),(0,-.55,97)],.5,'steel',8); lathe([(96,.5),(96.6,.85),(98.5,.85),(99,.5)],'brass',10,c=(0,-.55))
    box((0,4.75,97),(.6,1.2,1.8),'brass',.15); box((0,5.0,14),(1.6,.9,1.0),'dark',.2)
    # the lock on the right side: plate, cock with its flint, pan, frizzen
    box((2.55,1.5,10),(.7,3.4,14),'steel',.3); lathe([(4,.9)],'steel') if False else None
    tube([(3.1,1.6,6.5),(3.2,3.6,5.2),(3.1,5.6,5.8),(3.0,6.6,7.4)],[1.15,.8,.75,.95],'dark',8); box((3.0,6.6,8.0),(1.2,1.0,2.6),'dark',.2)
    box((3.2,3.2,11.4),(1.5,.8,3.0),'brass',.25); tube([(3.1,3.5,14.4),(3.1,5.2,13.4),(3.1,7.0,13.2)],[.75,.65,.55],'steel',8)
    for z in(4.8,15.6): tube([(2.7,.7,z),(3.15,.7,z)],.55,'brass',8)
    # trigger and its guard, the wrist's wrap
    tube([(0,-2.4,1.5),(0,-4.6,1.8),(0,-6.0,3.4),(0,-6.3,5.6),(0,-5.4,8.0),(0,-2.6,10.4)],[.7,.5,.5,.5,.5,.7],'brass',8); tube([(0,-2,5.2),(0,-3.7,5.6),(0,-5.0,4.9)],[.4,.38,.3],'steel',6)
    # leather round the wrist follows the stock
    W=[]
    for k in range(13):
        z=-13.5+k*.85; t=(z+18)/8 if z<-10 else (z+10)/6; a,b=((-4.4,4.7,2.4),(-1.8,3.0,2.05)) if z<-10 else ((-1.8,3.0,2.05),(-.3,2.3,1.85)); d,h,w=[p+(q-p)*t for p,q in zip(a,b)]; e=.12+(.2 if k%2 else 0)
        W.append([((w+e)*math.copysign(abs(math.cos(x))**.8,math.cos(x)),d+(h+e)*math.copysign(abs(math.sin(x))**.9,math.sin(x)),z) for x in [2*math.pi*(i+.5)/14 for i in range(14)]])
    skin(W,'leather')
    E,U=(-.77,-.64),(.64,-.77)
for v in bm.verts:
    e,u,z=v.co; v.co=(e*E[0]+u*U[0],-(e*E[1]+u*U[1]),z)
bmesh.ops.recalc_face_normals(bm,faces=bm.faces); bmesh.ops.triangulate(bm,faces=bm.faces)
me=bpy.data.meshes.new('SM'); bm.to_mesh(me); ob=bpy.data.objects.new('SM_WR_'+dict(firestaff='FireStaff').get(which,which.capitalize()),me); sc.collection.objects.link(ob); bpy.context.view_layer.objects.active=ob; ob.select_set(True)
me.shade_smooth() if False else None
sc.render.engine='CYCLES'; sc.cycles.samples=12; sc.cycles.device='CPU'
bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT'); bpy.ops.uv.smart_project(angle_limit=math.radians(60),island_margin=.004); bpy.ops.object.mode_set(mode='OBJECT')
P={'ruby':((.30,.008,.012),(.80,.03,.035),(1.0,.42,.22),.16,0.),'steel':((.21,.22,.235),(.46,.47,.49),(.80,.82,.84),.38,1.),'dark':((.045,.047,.055),(.12,.125,.14),(.42,.43,.46),.45,1.),'brass':((.20,.105,.03),(.50,.31,.10),(.86,.64,.28),.36,1.),'wood':((.050,.020,.011),(.135,.056,.028),(.30,.145,.075),.62,0.),'leather':((.032,.018,.012),(.088,.048,.028),(.21,.125,.075),.78,0.)}
img={k:bpy.data.images.new('T_%s_%s'%(which,k),1024,1024) for k in('BC','ORM','N')}
for k in('ORM','N'): img[k].colorspace_settings.name='Non-Color'
em={}
for m in MATS:
    mt=bpy.data.materials.new(m); mt.use_nodes=True; me.materials.append(mt); nt=mt.node_tree; nt.nodes.clear(); N=lambda t,**k:[(n:=nt.nodes.new(t)),[setattr(n,a,b) for a,b in k.items()]][0]; L=nt.links.new
    dk,md,lt,ro,mtl=P[m]
    tc=N('ShaderNodeTexCoord'); mp=N('ShaderNodeMapping'); L(tc.outputs['Object'],mp.inputs[0]); mp.inputs['Scale'].default_value=(1,1,.09) if m=='wood' else (1,1,.35) if m in('steel','dark') else (1,1,1)
    n1=N('ShaderNodeTexNoise'); n1.inputs['Scale'].default_value=1.5 if m=='wood' else .35; n1.inputs['Detail'].default_value=5; L(mp.outputs[0],n1.inputs['Vector'])
    n2=N('ShaderNodeTexNoise'); n2.inputs['Scale'].default_value=2.2; n2.inputs['Detail'].default_value=3; L(mp.outputs[0],n2.inputs['Vector'])
    r=N('ShaderNodeValToRGB'); r.color_ramp.elements[0].position=.30; r.color_ramp.elements[1].position=.72; r.color_ramp.elements[0].color=(*dk,1); r.color_ramp.elements[1].color=(*[md[i]*1.12 for i in range(3)],1); x=r.color_ramp.elements.new(.5); x.color=(*md,1); L(n1.outputs[0],r.inputs[0])
    bv=N('ShaderNodeBevel',samples=6); bv.inputs['Radius'].default_value=.35; ge=N('ShaderNodeNewGeometry'); dt=N('ShaderNodeVectorMath',operation='DOT_PRODUCT'); L(bv.outputs[0],dt.inputs[0]); L(ge.outputs['Normal'],dt.inputs[1])
    ed=N('ShaderNodeMapRange'); ed.inputs['From Min'].default_value=.995; ed.inputs['From Max'].default_value=.90; L(dt.outputs['Value'],ed.inputs['Value'])
    ao=N('ShaderNodeAmbientOcclusion',samples=12); ao.inputs['Distance'].default_value=3.
    # painted light: worn edges bright where the face turns out, hollows dark
    e2=N('ShaderNodeMath',operation='MULTIPLY'); L(ed.outputs[0],e2.inputs[0]); L(ao.outputs['AO'],e2.inputs[1])
    e3=N('ShaderNodeMath',operation='MULTIPLY'); L(e2.outputs[0],e3.inputs[0]); e3.inputs[1].default_value=.8 if mtl else .5
    mx=N('ShaderNodeMix',data_type='RGBA'); L(e3.outputs[0],mx.inputs[0]); L(r.outputs[0],mx.inputs[6]); mx.inputs[7].default_value=(*lt,1)
    am=N('ShaderNodeMapRange'); am.inputs['To Min'].default_value=.35; L(ao.outputs['AO'],am.inputs['Value'])
    ml=N('ShaderNodeMix',data_type='RGBA',blend_type='MULTIPLY'); ml.inputs[0].default_value=1; L(mx.outputs[2],ml.inputs[6]); L(am.outputs[0],ml.inputs[7])
    rr=N('ShaderNodeMapRange'); rr.inputs['To Min'].default_value=ro-.12; rr.inputs['To Max'].default_value=ro+.16; L(n2.outputs[0],rr.inputs['Value'])
    cb=N('ShaderNodeCombineColor'); L(ao.outputs['AO'],cb.inputs[0]); L(rr.outputs[0],cb.inputs[1]); cb.inputs[2].default_value=mtl
    ea=N('ShaderNodeEmission'); L(ml.outputs[2],ea.inputs[0]); eb=N('ShaderNodeEmission'); L(cb.outputs[0],eb.inputs[0])
    bp=N('ShaderNodeBump'); bp.inputs['Strength'].default_value=.35; bp.inputs['Distance'].default_value=.12; L(n2.outputs[0],bp.inputs['Height']); L(bv.outputs[0],bp.inputs['Normal'])
    bs=N('ShaderNodeBsdfPrincipled'); L(bp.outputs[0],bs.inputs['Normal']); o=N('ShaderNodeOutputMaterial'); t=N('ShaderNodeTexImage'); nt.nodes.active=t; em[m]=(nt,ea,eb,bs,o,t)
sc.render.bake.margin=6
for k,typ,s in(('BC','EMIT',1),('ORM','EMIT',2),('N','NORMAL',3)):
    for nt,*x in em.values(): nt.links.new(x[s-1].outputs[0],x[3].inputs[0]); x[4].image=img[k]; nt.nodes.active=x[4]
    if k=='N': sc.render.bake.normal_g='NEG_Y'
    bpy.ops.object.bake(type=typ); img[k].filepath_raw=OUT+'T_WR_%s_%s.png'%(dict(firestaff='FireStaff').get(which,which.capitalize()),k); img[k].file_format='PNG'; img[k].save()
# one material for the game, and a picture of it
for m in list(me.materials): pass
gm=bpy.data.materials.new('MI_WR_'+dict(firestaff='FireStaff').get(which,which.capitalize())); gm.use_nodes=True; nt=gm.node_tree; b=nt.nodes['Principled BSDF']
def T(k): t=nt.nodes.new('ShaderNodeTexImage'); t.image=img[k]; return t
nt.links.new(T('BC').outputs[0],b.inputs['Base Color']); sp=nt.nodes.new('ShaderNodeSeparateColor'); nt.links.new(T('ORM').outputs[0],sp.inputs[0]); nt.links.new(sp.outputs[1],b.inputs['Roughness']); nt.links.new(sp.outputs[2],b.inputs['Metallic'])
me.materials.clear(); me.materials.append(gm)
for p in me.polygons: p.material_index=0
me.calc_loop_triangles(); print('WEAPON',which,'tris',len(me.loop_triangles),'min',[round(min(v.co[i] for v in me.vertices),1) for i in range(3)],'max',[round(max(v.co[i] for v in me.vertices),1) for i in range(3)])
sc.unit_settings.scale_length=.01
bpy.ops.export_scene.fbx(filepath=OUT+'SM_WR_%s.fbx'%dict(firestaff='FireStaff').get(which,which.capitalize()),use_selection=True,object_types={'MESH'},apply_unit_scale=True,global_scale=1.0,axis_forward='-Z',axis_up='Y',mesh_smooth_type='FACE',use_tspace=False,path_mode='STRIP')
bpy.ops.wm.save_as_mainfile(filepath=OUT+which+'.blend')
W=bpy.data.worlds.new('w'); sc.world=W; W.use_nodes=True; W.node_tree.nodes['Background'].inputs[0].default_value=(.32,.36,.45,1); W.node_tree.nodes['Background'].inputs[1].default_value=.9
def area(p,e): l=bpy.data.lights.new('a','AREA'); l.energy=e; l.size=90; o=bpy.data.objects.new('a',l); sc.collection.objects.link(o); o.location=p; o.rotation_euler=(-V(p)).to_track_quat('-Z','Y').to_euler()
uv=V((U[0],-U[1],0)); ev=V((E[0],-E[1],0)); side=ev if which=='musket' else uv; oth=uv if which=='musket' else ev
area(tuple(side*160+oth*90+V((0,0,100))),260000); area(tuple(side*120-oth*160),90000)
cam=bpy.data.cameras.new('c'); cam.type='ORTHO'; cam.ortho_scale=(228 if which in('spear','firestaff') else 170); co=bpy.data.objects.new('c',cam); sc.collection.objects.link(co); sc.camera=co; cam.clip_end=2000
mid=V((0,0,(max(v.co.z for v in me.vertices)+min(v.co.z for v in me.vertices))/2)); fw=(-(side*1.0+oth*.28)).normalized(); co.location=mid-fw*400
z=V((0,0,1)); rt=z if True else z; import mathutils; up=rt.cross(fw)*-1; M=mathutils.Matrix((rt,up,-fw)).transposed(); 
if M.determinant()<0: up=-up; M=mathutils.Matrix((rt,up,-fw)).transposed()
co.rotation_euler=M.to_euler()
sc.render.resolution_x=1200; sc.render.resolution_y=300; sc.cycles.samples=24; sc.view_settings.view_transform='Standard'; sc.render.filepath=OUT+which+'.png'; bpy.ops.render.render(write_still=True)
