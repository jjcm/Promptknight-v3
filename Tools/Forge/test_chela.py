"""Small tests for the free-arm and weight-layout contracts."""
import unittest
import numpy as np

import chela
from carapace import fan,leg


class Pincers(unittest.TestCase):
    def test_jacket_does_not_grow_human_legs(self):
        import json
        import crawler_brief as c
        original='A crab in a tailored navy business suit with a coral tie and six walking legs'
        extra=original+', crisp white shirt, and polished black shoes. Two claws.'
        design=c.refine(original,extra)
        self.assertEqual(design,original+', crisp white shirt. Two claws.')
        self.assertEqual(c.refine(original,extra,reference=True),extra)
        for request in (original+' with boots',original+' on human legs',
                        'An anthropomorphic crab in a tuxedo','A beetle in a blazer'):
            self.assertEqual(c.refine(request,extra),extra)
        spec=dict(original=original,prompt=design,rig='crawler',pairs=3)
        caption=json.dumps(dict(high_level_description=extra,camera='high',
                compositional_deconstruction=dict(elements=[dict(type='obj',desc='Black shoes')])))
        revised=c.shell_caption(spec,caption)
        self.assertNotIn('shoes',revised.lower())
        self.assertIn('Exactly six',revised)
        self.assertIn('coral tie',revised)
        self.assertEqual(json.loads(revised)['camera'],'high')
        clean=caption.replace('black shoes','glass buttons').replace('Black shoes','Glass buttons')
        options=[c.shell_caption(spec,clean,plate=i) for i in (1,2,3)]
        self.assertEqual(len(set(options)),3)
        for item in options:
            self.assertIn('Exactly six walking legs',item)
            self.assertIn('fan of three',item)
            self.assertIn('coral tie',item)
        self.assertEqual(c.shell_caption(spec,'unstructured'),'unstructured')
        self.assertEqual(c.shell_caption(dict(spec,original='Crab in a suit'),clean),clean)
        spec['original']+=' with black shoes'
        self.assertEqual(c.shell_caption(spec,caption),caption)

    def test_stalked_eyes_respect_explicit_pupil_choice(self):
        import crawler_brief as c
        def caption(note):
            prompt='A crab in a suit with six walking legs and red stalk eyes'+note
            return c.shell_caption(dict(original=prompt,prompt=prompt,rig='crawler',pairs=3),'{}')
        self.assertIn('dark pupil',caption(''))
        self.assertIn('red stalk eyes',caption(''))
        for text in (' under an eyepatch',' with bright yellow pupils',' covered by goggles',
                     ' glowing brightly',', pupilless',', featureless'):
            self.assertNotIn('dark pupil',caption(text))

    def test_four_feet_stays_in_private_study(self):
        from unittest.mock import patch
        from types import SimpleNamespace
        import os
        import crawler_brief as c,pack,readers
        key='p'+'4'*32
        original='A green praying mantis, four long walking legs, two folded blue raptorial forelegs.'
        spec=dict(rig='crawler',pairs=2,id=key,original=original)
        legs=np.array([[[0.,0.,.31],[.08,.4*s,.3],[x,s*y,z]]
                       for x,y,z in [(.6,.4,.74),(.28,.92,.08),(-.4,.98,.1)] for s in (1,-1)])
        self.assertEqual(chela.choose(legs,four_feet=True)[0],0)
        legs[1,-1,2]=.12
        with self.assertRaises(ValueError):chela.choose(legs,four_feet=True)
        names=['pelvis','chest','head','abdomen']+[n for j,s,_ in fan(3) for n in leg(j,s)]
        base=names+['nose','crest']
        fixed=names[:16]+chela.names('R')+chela.names('L')
        fields=fixed+base[-2:]
        order=chela.channels(base,fields)
        self.assertEqual(sorted(order),list(range(24)))
        self.assertEqual([base[i] for i in order[16:19]],leg(0,'R'))
        with self.assertRaises(ValueError):chela.channels(base,fields[:-3]+['pad2L','nose','crest'])
        feet=['pad0R','pad0L','pad1R','pad1L']
        actor=SimpleNamespace(spec=spec,kind='crawler',names=fixed,
             aux=dict(feet=feet,pairs=2,claws={}),parent=[-1]+[0]*15+[0,16,17,0,19,20])
        for mark in ('','other'):
            with patch.dict(os.environ,NIGHT_STUDY_FOREARMS=mark):
                self.assertFalse(c.requested(spec))
                with self.assertRaises(ValueError):pack.magic(actor)
        with patch.dict(os.environ,NIGHT_STUDY_FOREARMS=key):
            self.assertTrue(c.requested(spec))
            self.assertFalse(c.flexible(spec))
            self.assertFalse(c.requested(dict(spec,original='A crab with four walking legs')))
            self.assertIn('Exactly four individual walking legs',c.pose(spec,'front'))
            self.assertEqual(readers.family(spec),'legs6')
            self.assertEqual(pack.magic(actor),b'PNS6')
            self.assertEqual(pack.magic(actor,True),b'PNF2')
            actor.parent[-1]=18
            with self.assertRaises(ValueError):pack.magic(actor)
            actor.parent[-1]=20
            actor.aux['feet'][-1]='clawL'
            with self.assertRaises(ValueError):pack.magic(actor)

    def test_turn_uses_shell_markers(self):
        from types import SimpleNamespace
        from fit import shell_heading
        from pose import rz
        keys=['pelvis','chest','abdomen']+['coxa'+str(i)+side for i in range(3)for side in 'RL']
        actor=SimpleNamespace(kind='crawler',index={k:i for i,k in enumerate(keys)},parent=[-1]+[0]*8,aux={'claws':{}})
        rest=np.array([[0,0,0],[40,0,0],[-30,0,0]]+[[x,y,0]for x in (-20,0,20)for y in (14,-14)],float)
        times=np.linspace(0.,np.pi,120)
        target=-1.45*np.sin(times)
        obs=np.stack([rest@rz(t).T for t in target])
        shot=SimpleNamespace(actor=actor,names=keys,action='turn',points0=rest,points=obs,weights=np.ones_like(obs))
        obs+=np.stack([41*np.sin(times*2),22*np.cos(times),times],1)[:,None,:]
        obs[44:50,1:4,:]=230.
        shot.weights[44:50,1:4]=0.
        shot.weights[65:68]=0.
        np.testing.assert_allclose(shell_heading(shot),target,atol=.025)
        shot.action='walk'
        self.assertIsNone(shell_heading(shot))
        shot.action='glide'
        shot.points=np.broadcast_to(rest,obs.shape)
        self.assertIsNone(shell_heading(shot))

    def test_grip_can_let_go(self):
        from types import SimpleNamespace
        from fit import claw_guides
        keys=['pelvis']+[joint+side for side in 'RL' for joint in ('clawBase','clawElbow','claw')]
        actor=SimpleNamespace(kind='crawler',index={k:i for i,k in enumerate(keys)},names=keys,
                              parent=[-1,0,1,2,0,4,5],aux={'claws':{}})
        c=SimpleNamespace(actor=actor,action='smg',gun=1,names=keys,points0=np.arange(21.).reshape(7,3),
                          ref=SimpleNamespace(r=[np.eye(3)]),weights=np.ones((7,len(keys),3)))
        start,end,_,f=claw_guides(c)
        self.assertEqual(start,[1,4,2,5])
        self.assertEqual(end,[2,5,3,6])
        self.assertTrue((f[:,:2]==0).all() and (f[:,2:]>0).all())
        for action in ('reload','reload_smg','glide','swap','swing'):
            c.action=action
            self.assertIsNone(claw_guides(c))
        c.action='turn'
        c.gun=-1
        self.assertIsNone(claw_guides(c))
        c.weights[1,3,0]=0.
        f=claw_guides(c)[3]
        self.assertGreater(f[1,2,0],0.)
        self.assertEqual(np.count_nonzero(f),1)
        # Don't penalize a brief disappearance during an intentional reach.
        c.action='reload'
        self.assertIsNone(claw_guides(c))
        # A long loss from just one camera makes depth indeterminate.
        c.weights[1:6,end,0]=0.
        c.weights[3,3,0]=1.
        f=claw_guides(c)[3]
        self.assertEqual(f[3,2,0],0.)
        self.assertTrue((f[[0,6]]==0.).all())
        np.testing.assert_allclose(f[1,:,0],[.225,.225,.5,.5])
        for action in ('swing','swing_left','win','glide','swap'):
            c.action=action
            self.assertIsNone(claw_guides(c))
        c.action='run'
        np.testing.assert_allclose(claw_guides(c)[3][1,:,0],[.315,.315,.7,.7])

    def test_choice(self):
        legs=np.array([[[0.,0.,.31],[.08,.4*s,.3],[x,s*y,z]]
                       for x,y,z in [(.55,.7,.08),(.49,.31,.19),(.27,1.18,.07),(-.37,1.25,.08)] for s in [1,-1]])
        index,sorted_legs=chela.choose(legs)
        self.assertEqual(index,1)
        np.testing.assert_array_equal(sorted_legs,legs[[0,1,4,5,6,7,2,3]])
        ten=np.concatenate([legs,legs[-2:]+[-.3,0,0]])
        other,ordered=chela.choose(ten)
        self.assertEqual(other,1)
        np.testing.assert_array_equal(ordered,ten[[0,1,4,5,6,7,8,9,2,3]])
        for k,v in [(3,.07),(1,.24),(5,.31)]:
            trial=legs.copy()
            trial[k,2,2]=v
            with self.assertRaises(ValueError):chela.choose(trial)
        with self.assertRaises(ValueError):chela.choose(legs[:6])

    def test_five_pairs_and_claws(self):
        import crawler_brief as c,readers,pack
        from types import SimpleNamespace
        legs=np.array([[[0.,0.,.31],[.08,.4*s,.3],[x,s*y,z]]
                       for x,y,z in [(.58,.49,.81),(.44,.88,.07),(.27,1.15,.09),(-.1,1.18,.08),
                                     (-.33,1.17,.08),(-.53,.93,.1)] for s in [1,-1]])
        index,support=chela.choose(legs)
        self.assertEqual(index,0)
        np.testing.assert_array_equal(support[:-2],legs[2:])
        legs[-1,-1,2]=.33
        with self.assertRaises(ValueError):chela.choose(legs)
        spec=dict(original='A crab with ten walking legs',pairs=5,rig='crawler')
        self.assertTrue(c.requested(spec))
        self.assertFalse(c.flexible(spec))
        self.assertEqual(c.pairs(spec['original'],''),5)
        self.assertEqual(c.pairs('10-legged crab','eight legs'),5)
        self.assertFalse(c.requested(dict(spec,pairs=3)))
        self.assertEqual(readers.family(spec),'legs8')
        self.assertIn('ten individual walking legs',c.pose(spec,'front view'))
        layout=['pelvis','chest','head','abdomen']+[n for j,s,_ in fan(5) for n in leg(j,s)]
        base=layout[:28]+['nose','crest']
        for claw in [False,True]:
            extra=chela.names('R')+chela.names('L') if claw else []
            full=layout+extra+base[-2:]
            self.assertEqual(chela.channels(base,full),[*range(28),*range(22,28),
                             *range(4,10 if claw else 4),28,29])
            with self.assertRaises(ValueError):chela.channels(base,full[:-1]+['clawL'])
        for pairs,code,preview in [(3,b'PNS6',b'PNF2'),(4,b'PNS6',b'PNF2'),(5,b'PNS7',b'PNF3')]:
            a=SimpleNamespace(kind='crawler',aux=dict(pairs=pairs,feet=list(range(pairs*2))))
            self.assertEqual(pack.magic(a),code)
            self.assertEqual(pack.magic(a,True),preview)
            a.aux['feet'].pop()
            with self.assertRaises(ValueError):pack.magic(a)

    def test_stalks(self):
        from scipy.spatial import cKDTree
        dx=.009
        yy,xx=np.mgrid[-.022:.022:dx,-.022:.022:dx]
        base=np.c_[xx.ravel(),yy.ravel(),np.zeros(xx.size)]
        trunk=np.vstack([base+[0,0,z] for z in np.arange(.64,.84,dx)])
        q=np.vstack([trunk+[0,-.15,0],trunk+[0,.15,0],trunk+[-.1,0,0],trunk+[.07,.255,0]])
        support=np.ones(len(q))
        support[-len(trunk):]=0.
        graph=cKDTree(q).sparse_distance_matrix(cKDTree(q),1.25*dx,output_type='coo_matrix').tocsr()
        sites,floor=chela.stalks(q,graph,support,.125)
        self.assertLess(floor,.8)
        np.testing.assert_allclose(sites[:,1],[-.15,.15],atol=.005)
        self.assertIsNone(chela.stalks(q,graph,np.ones(len(q)),.125))
        # One remaining tip and the hat should never identify a pair.
        support[:len(trunk)]=0.
        self.assertIsNone(chela.stalks(q,graph,support,.125))

    def test_split_pupils(self):
        import eyecaps
        from types import SimpleNamespace
        el,az=np.mgrid[-1.32:1.32:36j,-np.pi:np.pi:64j]
        z=np.sin(el.ravel())
        u=np.cos(el.ravel())*np.sin(az.ravel())
        x=np.cos(el.ravel())*np.cos(az.ravel())
        xx=x-.31*np.maximum(x,0)*np.exp(-(u/.33)**2)
        tone=np.tile([40,96,142],(len(z),1))
        tone[(abs(z)<.46)&(x>.36)]=10
        q=np.c_[xx,u,z]*.043+[.14,-.105,.84]
        l=np.array([.14,-.105,.861])
        r=l*[1,-1,1]
        pts=np.vstack([q,q*[1,-1,1]])
        rgb=np.stack([tone,tone]).astype('u1')
        uv=np.indices(rgb.shape[:2]).reshape(2,-1).T[:,::-1]
        m=dict(v=pts,tex=rgb,uv=(uv+.5)/[len(z),2])
        spec=dict(prompt='Blue crab wearing a tiny beret')
        data=dict(claws=dict(raised=True,stalks=[l,r]))
        a=SimpleNamespace(kind='crawler',h=1.,aux=data,spec=spec,surface=lambda:m)
        caps=eyecaps.locate(a)
        self.assertEqual(2,len(caps))
        self.assertAlmostEqual(.043,caps[0][1],delta=.002)
        eyecaps.round_caps(m,caps)
        self.assertGreater(np.linalg.norm(pts-m['v'],axis=1).max(),.004)
        np.testing.assert_allclose(m['v'][:len(z)]*[1,-1,1],m['v'][len(z):])
        m['v']=pts
        for name in ('four eyed crab','compound eyes','goggles','two pairs of black pupils','double lens'):
            spec['original']=name
            self.assertEqual([],eyecaps.locate(a),name)
        spec.pop('original')
        # A single mark or a naturally smooth dome is left intact.
        pts[len(z):,0]=.14+x*.043
        self.assertEqual([],eyecaps.locate(a))
        pts[len(z):,0]=q[:,0]
        rgb[1]=124
        self.assertEqual([],eyecaps.locate(a))

    def test_reader(self):
        layout=['pelvis','chest','head','abdomen']+[n for j,s,_ in fan(3) for n in leg(j,s)]
        base=layout+['nose','crest']
        added=layout+chela.names('R')+chela.names('L')+base[-2:]
        self.assertEqual(chela.channels(base,added),[*range(22),*range(4,10),22,23])
        with self.assertRaises(ValueError):chela.channels(base,[*added[:-1],'jaw'])

    def test_reader_eight_feet(self):
        layout=['pelvis','chest','head','abdomen']+[n for j,s,_ in fan(4) for n in leg(j,s)]
        base=layout+['nose','crest']
        added=layout+chela.names('R')+chela.names('L')+base[-2:]
        self.assertEqual(chela.channels(base,added),[*range(28),*range(4,10),28,29])
        with self.assertRaises(ValueError):chela.channels(base,added[:-1])

    def test_measure_both_sockets(self):
        from types import SimpleNamespace
        import pincer
        # Two open pincers with a 10 cm bite and a translational offset.
        # Closing either side should invalidate the paired attachment.
        def model(close=False,short=False,tilt=0.):
            nodes=[]
            cells=[]
            weights=[]
            keys=dict(clawR=24,clawL=27)
            rest=np.zeros((28,3))
            for name,k in keys.items():
                s=name[-1]
                sign=1. if s=='R' else -1.
                rest[k]=[50.,34.*sign,23.]
                offset=len(nodes)
                for z in range(-15,16):
                    for y in range(-20,16):
                        x=2. if s=='R' else 2.5
                        if short and z>0:x+=18.
                        c,d=np.cos(tilt),np.sin(tilt)
                        nodes.append(rest[k]+np.array([x,(y*c+z*d)*sign,z*c-y*d]))
                        weights.append([k,0,0,0])
                        v=len(nodes)-1
                        if (v-offset)%36 and z>-15 and (abs(z-.5)>4.5 or y>-2 or (s=='L' and close)):
                            cells.extend([[v-37,v-36,v],[v-37,v,v-1]])
            m=dict(v=np.array(nodes),joints=np.array(weights),weights=np.tile([1.,0.,0.,0.],(len(nodes),1)),f=np.array(cells))
            return SimpleNamespace(aux={'claws':{}},index=keys,p=rest,kind='crawler',
                                   at=lambda name:rest[keys[name]],surface=lambda:m,h=102.)
        a=model()
        sockets=pincer.stamp(a)
        self.assertEqual(len(sockets),2)
        self.assertAlmostEqual(sockets[0][0],2.,places=3)
        self.assertAlmostEqual(sockets[0][1],-sockets[1][1],places=2)
        self.assertAlmostEqual(sockets[0][3],5.,delta=.7)
        self.assertEqual(len(pincer.packet(a)),36)
        self.assertTrue(pincer.packet(a).startswith(b'JAW1'))
        self.assertIsNone(pincer.stamp(model(close=True)))
        self.assertIsNone(pincer.stamp(model(short=True)))
        self.assertEqual(pincer.packet(model(close=True)),b'')
        # Cupped claws that open toward the ceiling, with and without a
        # second open jaw. Measure the returned offsets in mesh space.
        theta=np.radians(64.)
        for close in (False,True):
            a=model(close=close,tilt=theta)
            a.aux['claws']['raised']=True
            self.assertIsNone(pincer.pocket(a,'R'))
            pair=pincer.stamp(a)
            if close:
                self.assertIsNone(pair)
                continue
            self.assertEqual(len(pair),2)
            for (x,y,z,r),sign in zip(pair,(1,-1)):
                self.assertAlmostEqual(z*np.cos(theta)+y*sign*np.sin(theta),.5,delta=.88)
                self.assertAlmostEqual(r,5.,delta=.86)
                self.assertGreater(z,2.)
            self.assertAlmostEqual(pair[0][1],-pair[1][1],delta=.05)

    def test_grip_edges(self):
        from pincer import embraces
        block=np.array([[-1,-1,1],[1,-1,1],[0,1,1]],float)
        both=np.stack((block,-block))
        self.assertTrue(embraces(both))
        self.assertFalse(embraces(both[:1]))
        self.assertFalse(embraces(both*.87))
        self.assertFalse(embraces(both*1.11))
        both[1,:,0]+=3
        self.assertFalse(embraces(both))

    def test_airborne_jaws(self):
        from carapace import find_feet
        # Three distinct feet and a higher claw on each side. No
        # elevation allowance is permitted on a walking spider.
        vol=np.zeros((94,146,81),bool)
        base=np.array([-.47,-.73,-.05])
        for k,(x,y,z) in enumerate(((21,50,5),(40,59,5),(58,48,5),(78,32,29))):
            for s in (1,-1):
                j=73+s*y
                vol[x-5:x+5,j-4:j+5,z:76]=True
        with self.assertRaises(ValueError):find_feet(vol,base,.01,4)
        pts,_=find_feet(vol,base,.01,4,True)
        self.assertEqual(pts.shape,(4,2,3))
        self.assertTrue((pts[0,:,2]>.21).all())
        # No fourth pair should be invented from one raised limb.
        vol[73:83,101:110,:]=0
        with self.assertRaises(ValueError):find_feet(vol,base,.01,4,True)

    def test_two_overhead_claws(self):
        from carapace import find_feet
        base=np.array([-.53,-.81,-.05])
        v=np.zeros((112,162,111),bool)
        for s in (1,-1):
            for x,y in ((22,52),(42,67),(61,52)):
                j=81+s*y
                v[x-4:x+5,j-4:j+5,5:47]=True
            j=81+s*24
            v[76:91,j-8:j+8,53:104]=True
        # A tall central decoration touches neither of the held claws.
        v[13:39,64:99,47:98]=True
        feet,_=find_feet(v,base,.01,4,True)
        self.assertEqual(feet.shape,(4,2,3))
        self.assertTrue((feet[-1,:,2]>.68).all())
        self.assertTrue((feet[:-1,:,2]<.16).all())
        with self.assertRaises(ValueError):find_feet(v,base,.01,4)
        with self.assertRaises(ValueError):find_feet(v,base,.01,5,True)
        # Some shells tower over a pair of half-height claws. The lower
        # slice still needs two symmetric projections and distinct feet.
        middle=v.copy()
        middle[76:91,:,79:]=False
        pts,_=find_feet(middle,base,.01,4,True)
        self.assertTrue((pts[-1,:,2]>.485).all() and (pts[-1,:,2]<.58).all())
        middle[76:91,97:113,:]=False
        with self.assertRaises(ValueError):find_feet(middle,base,.01,4,True)
        # Losing one raised limb or a walking foot must reject the fit.
        for start,end in ((97,113),(25,34)):
            damaged=v.copy()
            damaged[:,start:end,:]=False
            with self.assertRaises(ValueError):find_feet(damaged,base,.01,4,True)

    def test_eight_feet_and_two_raised_claws(self):
        from carapace import find_feet
        vol=np.zeros((106,148,72),bool)
        base=np.array([-.5,-.74,-.05])
        for s in (1,-1):
            for x,y,z in ((14,48,5),(35,58,5),(60,56,5),(84,46,5),(84+s*3,21,30)):
                j=74+s*y
                vol[x-5:x+5,j-4:j+5,z:70]=True
        pts,_=find_feet(vol,base,.01,5,True)
        index,chains=chela.choose(pts.reshape(-1,1,3))
        self.assertEqual(len(chains),10)
        self.assertTrue((pts[index,:,2]>.21).all())
        self.assertTrue((np.array(chains)[:8,:,2]<.10).all())
        with self.assertRaises(ValueError):find_feet(vol,base,.01,4,True)

    def test_casting(self):
        import crawler_brief as c
        for animal in ('a cobalt crab','Mechanical crayfish','a river crawdad','Lobster with a hat'):
            n=c.pairs(animal,'animal with eight legs')
            self.assertEqual(n,3)
            spec=dict(rig='crawler',pairs=n,prompt='eight legs',original=animal)
            self.assertTrue(c.requested(spec))
            pose=c.pose(spec,'A low standing insect.')
            self.assertNotIn('insect',pose)
            self.assertIn('both raised claws',pose)
        for text in ('clawless crab','horseshoe crab','lobster without its front claws','pincer-free crab','lobster with no chelipeds'):
            self.assertFalse(c.requested(dict(rig='crawler',pairs=3,original=text)))
        self.assertEqual(c.pairs('eight-legged crab','six legs'),4)
        self.assertEqual(c.pairs('8 thick bent walking legs on a crab','six legs'),4)
        self.assertEqual(c.pairs('spider with six chunky jointed walking legs','8 legs'),3)
        self.assertEqual(c.pairs('a tiny scorpion',''),4)
        self.assertTrue(c.flexible({'original':'A blue crab with a red beret'}))
        self.assertFalse(c.flexible({'original':'A crab with eight walking legs'}))
        self.assertFalse(c.flexible({'prompt':'six legs'}))

    def test_headwear(self):
        import crawler_brief as c
        text='Blue crab wearing a little red beret tilted jauntily over one eye.'
        plain='Blue crab with a little red beret'
        self.assertIn('high on the crown',c.refine(plain,text))
        self.assertIn('Both eyes fully visible',c.pose(dict(rig='crawler',pairs=3,original=plain),'front'))
        for suffix in (' and an eye patch',' covering the right eye',' and a low brim',
                       ' and one green eye',' concealing its eyes',' and a monocle',' with eyes hidden'):
            self.assertEqual(c.refine(plain+suffix,text),text)
        self.assertEqual(c.refine('A blue crab',text),text)

    def test_legs(self):
        base=dict(rig='crawler',pairs=3,prompt='Two cream pincers on a strawberry crab.')
        self.assertTrue(chela.requested(base))
        self.assertTrue(chela.requested(dict(base,original='Crab with bright claws')))
        self.assertFalse(chela.requested(dict(base,original='Crab with no pincers')))
        self.assertFalse(chela.requested(dict(base,original='Metal tiger with claws')))
        self.assertTrue(chela.requested(dict(base,pairs=4)))
        self.assertTrue(chela.requested(dict(base,pairs=4,original='an eight-legged crab')))
        self.assertFalse(chela.requested(dict(base,pairs=4,original='crab with six walking legs')))
        self.assertFalse(chela.requested(dict(base,pairs=3,original='8-legged crab')))
        self.assertFalse(chela.requested(dict(base,rig='biped')))


class Forearms(unittest.TestCase):
    def example(self,turn=0.,dip=0.):
        from types import SimpleNamespace
        from pose import Pose,ry,rz
        from timing import Motion
        links=['pelvis','foot']+chela.names('R')+chela.names('L')
        parent=np.array([-1,0,0,2,3,0,5,6])
        rest=np.array([[0.,0.,30.],[0.,0.,0.],[15,12,30],[40,50,66],[75,38,21],
                       [15,-12,30],[40,-50,66],[75,-38,21]])
        mesh=dict(v=np.array([[74.,38.,13.],[75.,-38.,13.]]),
                  joints=np.array([[4,0,0,0],[7,0,0,0]]),weights=np.array([[1.,0.,0.,0.]]*2))
        actor=SimpleNamespace(index={k:i for i,k in enumerate(links)},h=100.,p=rest,parent=parent,
                rel=rest-rest[parent],aux=dict(pairs=2,claws={}),surface=lambda:mesh)
        poses=[]
        for u in np.linspace(0.,np.pi,61):
            p=Pose(actor)
            p.r[2:5]=rz(turn*np.sin(u))@ry(dip*np.sin(u))
            p.fk()
            poses.append(p)
        return Motion(actor,'test',poses,1.,False,{})

    def test_only_correct_free_folded_arms(self):
        for options in (dict(pairs=3),dict(pairs=2,claws=dict(sockets=[]))):
            clip=self.example(turn=-1.)
            clip.actor.aux=options
            chela.safe_forearms(clip)
            self.assertFalse(clip.meta)
        clean=self.example(turn=-.08,dip=.08)
        chela.safe_forearms(clean)
        self.assertFalse(clean.meta)

    def test_recover_crossed_sides_without_retiming(self):
        clip=self.example(turn=-1.15)
        p,r=clip.matrices()
        self.assertLess(p[:,4,1].min(),-20.)
        chela.safe_forearms(clip)
        after,turn=clip.matrices()
        self.assertGreater(after[:,4,1].min(),20.)
        self.assertLess(clip.meta['forearms']['R']['blend'],.88)
        self.assertTrue(np.array_equal(turn[:,[0,1,5,6,7]],r[:,[0,1,5,6,7]]))

    def test_folded_elbow_lifts_around_stationary_shoulder(self):
        from inspect_motion import vertices
        clip=self.example(dip=.31)
        p,r=clip.matrices()
        def low(pos,rot):return vertices(clip.actor,pos,rot,[0])[:,:,2].min()
        self.assertLess(low(p,r),-3.)
        chela.safe_forearms(clip)
        after,turn=clip.matrices()
        self.assertGreater(low(after,turn),.2)
        np.testing.assert_allclose(p[:,:3],after[:,:3])
        np.testing.assert_allclose(turn[:,2].swapaxes(-1,-2)@turn[:,3],r[:,2].swapaxes(-1,-2)@r[:,3],atol=1e-8)
        with self.assertRaisesRegex(ValueError,'floor contact'):chela.safe_forearms(self.example(dip=.66))

    def test_folded_limb_beneath_the_pivot_cannot_be_raised(self):
        clip=self.example()
        clip.actor.surface()['v'][0]=[15.,38.,-1.]
        with self.assertRaisesRegex(ValueError,'below hinge'):chela.safe_forearms(clip)


if __name__=='__main__':
    unittest.main()
