"""Small closed fixtures for bilateral alignment. No studio renderer required."""
import unittest
import cv2
import numpy as np
import facing


class Facing(unittest.TestCase):
    def test_hover_pivot_has_the_same_surface_and_parent(self):
        """Keep the warm-start exception tied to the actual landmark convention."""
        from types import SimpleNamespace
        import camera,floatrig,reader_plan
        points=np.random.default_rng(31).uniform([-72.,-46.,0.],[86.,42.,93.],size=(700,3))
        def fit(subject):
            a=SimpleNamespace(spec=dict(original=subject),v=points,size=np.ptp(points,axis=0),
                kind='hover',key='fixture',names=[],parent=[],p={},aux={})
            a.h=a.size[2]
            def add(name,position,parent,**kwargs):
                a.p[name]=position
                a.names.append(name)
                a.parent.append(parent)
            a.at=a.p.get
            a.add=add
            floatrig.install(a)
            labels=[k['name'] for k in camera.design(a)['keypoints']]
            return a,labels,floatrig.weights(a,points)
        solid,left,w=fit('metal drone')
        soft,right,v=fit('floating jellyfish')
        self.assertTrue(solid.aux['rigid'] and not soft.aux['rigid'])
        self.assertTrue(reader_plan.floating_landmarks('hover',left,right))
        self.assertEqual(solid.parent,soft.parent)
        np.testing.assert_array_equal(solid.at('motor'),soft.at('keel'))
        np.testing.assert_array_equal(w,v)

    def dome(self,pupils='LR',offset=0,color=(185,187,192,255)):
        a=np.zeros((124,124,4),'uint8')
        cv2.circle(a,(62,62),56,(118,126,203,255),-1)
        for side in pupils:
            x={'L':43,'R':81}[side]
            cv2.circle(a,(x,32+offset),9,color,-1)
        return facing.patch(a)

    def test_reverse_face(self):
        target=self.dome()
        empty=self.dome('')
        rear=self.dome(offset=9)
        verdict=facing.score(target,empty,rear)
        self.assertTrue(verdict['turn'])
        self.assertEqual(verdict['back']['offset'],[9,0])
        self.assertFalse(facing.score(target,rear,empty)['turn'])

    def test_ambiguous_projections_leave_yaw(self):
        full=self.dome()
        empty=self.dome('')
        for source,front,rear in [(full,full,full),(full,empty,self.dome('R')),
                                  (full,empty,self.dome('L')),(empty,empty,full),
                                  (full,empty,self.dome(color=(119,127,205,255)))]:
            self.assertFalse(facing.score(source,front,rear)['turn'])

    def test_no_modification_to_directed_actors_or_bad_images(self):
        for spec in [dict(rig='biped'),dict(rig='crawler'),dict(rig='hover',yaw=0.)]:
            self.assertIsNone(facing.choose(spec,None,'invalid'))
        self.assertIsNone(facing.choose(dict(rig='hover'),None,None))
        self.assertIsNone(facing.patch(np.zeros((60,60,3),'uint8')))
        self.assertIsNone(facing.patch(np.zeros((60,60,4),'uint8')))

    def test_a_rear_decoration_is_not_a_face(self):
        for original in ('An eyeless moon jelly','A bright blue body without any eyes',
                         'An eel with eye-like markings along its tail',
                         'A butterfly with eyespots','A drone, visor closed',
                         'A tiny comet, tail painted with two eyes',
                         'A fish with two spots resembling eyes','A cyclops',
                         'An animal with its eyes shut'):
            self.assertIsNone(facing.choose(dict(rig='hover',original=original,
                                                prompt='A pair of pearl eyes'),None,'unused'))
        self.assertFalse(facing.paired_eyes(dict(original='A floating glass bauble')))
        self.assertTrue(facing.paired_eyes(dict(original='A jellyfish with two big pearl eyes')))

    def test_stylized_face_beats_rear_spots(self):
        face=self.dome(color=(255,163,58,255))
        spots=self.dome(offset=-5,color=(241,205,112,255))
        self.assertFalse(facing.score(face,face,spots)['turn'])


if __name__=='__main__':unittest.main()
