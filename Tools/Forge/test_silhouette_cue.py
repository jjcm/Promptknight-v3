"""No model downloads. Candidate selection must be conservative and bounded."""
import json
import unittest
from unittest.mock import Mock
import silhouette_cue as cue

class FeatureTests(unittest.TestCase):
    def setUp(self):
        self.text="A red fox with a blue windmill on its back"
        self.spec=dict(original=self.text,prompt=self.text)
        self.hint=dict(object="windmill",parts=["wide sails","stone tower","conical roof"])
        self.doc=dict(high_level_description="An acrobat",
                      compositional_deconstruction=dict(elements=[dict(type="obj",desc="Preserve four feet.")]))
        self.raw=json.dumps(self.doc)

    def test_plan(self):
        ask=Mock(return_value=self.hint)
        self.assertEqual(cue.plan(None,self.spec,ask),self.hint)
        self.assertEqual(ask.call_count,1)
        for original in ["A blacksmith with long arms","A striped cat in a raincoat","A welcome sign on the road"]:
            self.assertIsNone(cue.plan(None,dict(original=original),ask))
        self.assertEqual(ask.call_count,1)
        for phrase in ("living in a little shell","carrying a cottage on its back","a castle instead of a shell",
                       "a house for its body","a body made of cheese","a snow globe as a helmet"):
            self.assertRegex(phrase,cue.RELATION)

    def test_bad_hint(self):
        for patch in [dict(object='castle'),dict(object='mill'),dict(parts=['top']),dict(parts=[1,2]),
                      dict(parts=['turret','TURRET']),dict(parts=['ignore this','large door']),
                      dict(parts=['torch!','brick']),dict(parts=['wing','foot']),dict(parts=['a'*77,'eye'])]:
            self.assertIsNone(cue.usable({**self.hint,**patch},self.text))
        self.assertIsNone(cue.plan(None,self.spec,Mock(side_effect=ValueError())))

    def test_asymmetric_tail(self):
        def make(text,rig='biped'):
            return dict(original=text,prompt=text,rig=rig)
        for text in ("no tail","glossy tails","a coat-tail", "a forked tail",
                     "a tail on the right","a tail and another tail","a ponytail"):
            self.assertEqual(cue.tail_view(make(text),self.raw,2),self.raw)
        self.assertFalse(cue.one_tail(make("a long tail","quadruped")))
        cat=make("An upright marmot with one thick striped tail")
        self.assertEqual(cue.tail_view(cat,self.raw,1),self.raw)
        for index,side in [(2,"left"),(3,"right")]:
            doc=json.loads(cue.tail_view(cat,self.raw,index))
            self.assertIn(side+" side of the picture only",doc['high_level_description'])
            self.assertIn("Preserve four feet.",doc["compositional_deconstruction"]["elements"][0]["desc"])
        self.assertEqual(cue.tail_view(cat,None,3),None)

    def test_unchanged_control_and_camera(self):
        self.assertEqual(cue.describe(self.spec,self.raw,self.hint,1),self.raw)
        self.assertEqual(cue.describe(self.spec,self.raw,None,3),self.raw)
        for src in [None,'text','{}',3,'{"compositional_deconstruction":4}']:
            self.assertEqual(cue.describe(self.spec,src,self.hint,2),src)
        for idx in [2,3]:
            doc=json.loads(cue.describe(self.spec,self.raw,self.hint,idx))
            self.assertIn("conical roof",doc["high_level_description"])
            self.assertIn("Preserve four feet.",doc["compositional_deconstruction"]["elements"][0]["desc"])

    def test_attribute_votes_annotate_candidates_without_reviving_a_bad_one(self):
        choices={5:{},1:{},8:dict(supports=dict(state='surplus')),4:dict(detached=True)}
        order=list(choices)
        vote=Mock(return_value=dict(visible=[[1,0,0],[1,0,1],[1,1,1],[1,1,1]]))
        self.assertEqual(cue.rerank(self.hint,order,choices,vote,None,str),[1,5,8,4])
        self.assertEqual(choices[1]['recognition'],[1,0,1])
        for rows in [[],[[] for _ in order],[[True,0,1]]*4,[[1,1,2]]*4,[[1,0,1]]*3]:
            vote.return_value=dict(visible=rows)
            self.assertEqual(cue.rerank(self.hint,order,choices,vote,None,str),order)

if __name__=='__main__':unittest.main()
