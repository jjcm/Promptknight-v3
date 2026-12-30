"""Check word counts and denominators without a GPU or language model."""
from pathlib import Path
import json
import sys
import unittest

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'Tools'/'Forge'))
import brief
import casting_matrix as cm


class CastingStudy(unittest.TestCase):
    def setUp(self):
        self.record=json.loads((ROOT/'Proof/Validation/Timing/GPU/Casting.json').read_text())
        self.rows={f:[] for f in cm.FORMS}
        for case in self.record['cases']:
            for f,item in case['results'].items():
                self.rows[f].append(dict(key=case['case'],format='ok',attributes=len(case['terms']),
                    anatomy=item['rig']==case['expected'],**item))

    def test_archived_counts(self):
        self.assertEqual(cm.report(brief,self.rows),self.record)

    def test_declines_and_format_errors_keep_denominator(self):
        for fail in ('declined','empty'):
            self.rows['split'][0]=dict(key='helmet',format=fail)
            stats=cm.report(brief,self.rows)['totals']['split']
            self.assertEqual((stats['cases'],stats['valid'],stats['anatomy_matches']),(16,15,15))
            self.assertEqual((stats['details_total'],stats['details_kept']),(50,46))

    def test_unpaired_or_duplicate_cases(self):
        with self.assertRaises(ValueError):cm.report(brief,{'standard':self.rows['standard']})
        self.rows['compact'][2]=self.rows['compact'][1]
        with self.assertRaises(ValueError):cm.report(brief,self.rows)

    def test_misclassified_and_unrequested_terms(self):
        row=self.rows['split'][0]
        row['rig']='radial'
        with self.assertRaises(ValueError):cm.report(brief,self.rows)
        row['anatomy']=False
        self.assertEqual(cm.report(brief,self.rows)['totals']['split']['anatomy_matches'],15)
        for bad in (['white'],['red','red']):
            row['missing']=bad
            with self.assertRaises(ValueError):cm.report(brief,self.rows)


if __name__=='__main__':
    unittest.main()
