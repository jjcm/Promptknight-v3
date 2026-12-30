"""A short, malformed model response must not discard a valid character."""
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parent))
import artist
import brief
import fal_sketch


class Casting(unittest.TestCase):
    def setUp(self):
        temp=tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.addCleanup(os.chdir,os.getcwd())
        os.chdir(temp.name)
        Path('Plates').mkdir()
        self.log=Path('Plates/casting.json')
        self.env=self.enterContext(patch.dict(os.environ,{'NIGHT_CAST_REVIEW':''}))
        self.job=dict(id='p'+'b'*32,prompt='A tall yellow pencil with a small purple hat.',rig='biped')
        self.valid=dict(rig='hover',name='Scribble',size='regular',design=self.job['prompt'])

    def test_reply_must_be_whole(self):
        self.assertEqual(brief.reply('```json\n{"size":"regular"}\n```'),{'size':'regular'})
        for value in ('',None,'aborted','{"rig":"hover","name":"P','{"rig":null,}',
                      '{"rig":"biped","rig":"hover"}','[{"rig":"biped"}]','{} {}'):
            with self.subTest(value=value),self.assertRaises(brief.FormatError):brief.reply(value)
        for value in ({'rig':'unknown'},[],dict(self.valid,name=None),dict(self.valid,size=[]),
                      dict(self.valid,design=''),dict(self.valid,rig={})):
            with self.assertRaises(brief.FormatError):brief.checked_cast(value)

    def test_standard_is_unchanged_and_saved(self):
        with patch.object(brief,'ask',return_value=self.valid) as ask:
            spec=artist.casting(None,self.job,None)
            self.assertEqual(artist.casting(None,self.job,None),spec)
        self.assertEqual(ask.call_count,1)
        self.assertFalse(self.log.exists())
        self.assertEqual(spec['rig'],'hover')

    def test_truncated_answer_keeps_model_and_reference_loaded(self):
        bad=brief.FormatError('incomplete')
        image=object()
        engine=object()
        with patch.object(brief,'ask',side_effect=[bad,self.valid]) as ask:
            spec=artist.casting(engine,self.job,image)
        standard,retry=(x.args for x in ask.call_args_list)
        self.assertIs(retry[0],engine)
        self.assertIn(standard[1],retry[1])
        self.assertIn('yellow',retry[1])
        self.assertIn('purple',retry[1])
        self.assertNotIn('pencil',retry[1])
        self.assertEqual(standard[2],retry[2])
        self.assertIs(retry[2][-1]['image'],image)
        self.assertGreater(retry[3],232)
        self.assertEqual(spec['prompt'],self.job['prompt'])
        log=json.loads(self.log.read_bytes())
        self.assertEqual(log['selected'],'compact')
        self.assertEqual(log['attempts'],[dict(form='standard',issue='incomplete')])
        self.assertNotIn('yellow',self.log.read_text())

    def test_refusal_including_partial_is_terminal(self):
        for answer in ['{"rig":"decline"}','{"rig":"decline",','Sorry, I cannot do this.',
                       '{"rig":"decline"} {"rig":"hover"}','{"rig":"DECLINE"}']:
            with self.subTest(answer=answer),patch.object(brief,'ask',return_value=brief.reply(answer)) as ask:
                self.assertIsNone(artist.casting(None,self.job,None))
                self.assertEqual(ask.call_count,1)
                self.assertFalse(self.log.exists())

    def test_transport_and_provider_errors_never_buy_a_replacement(self):
        with patch.object(brief,'ask',side_effect=TimeoutError) as ask:
            with self.assertRaises(TimeoutError):artist.casting(None,self.job,None)
            self.assertEqual(ask.call_count,1)
        agent=Mock()
        agent.call.return_value={'error':'provider error','output':'{}'}
        with self.assertRaises(ValueError) as err:
            fal_sketch.Artist.ask(agent,'system',[],128)
        self.assertNotIsInstance(err.exception,brief.FormatError)
        agent.call.assert_called_once()
        self.assertFalse(self.log.exists())

    def test_resume_after_interrupt_reuses_the_next_form(self):
        with patch.object(brief,'ask',side_effect=[brief.FormatError('incomplete'),InterruptedError]):
            with self.assertRaises(InterruptedError):artist.casting(None,self.job,None)
        with patch.object(brief,'ask',return_value=self.valid) as ask:
            self.assertEqual(artist.casting(None,self.job,None)['rig'],'hover')
            self.assertEqual(ask.call_count,1)
            self.assertIn(brief.COMPACT,ask.call_args.args[1])

    def test_only_a_reviewed_retry_can_split_fields(self):
        with patch.object(brief,'ask',side_effect=[{},brief.FormatError('unsafe text never saved')]) as ask:
            with self.assertRaises(brief.FormatError):artist.casting(None,self.job,None)
            with self.assertRaises(brief.FormatError):artist.casting(None,self.job,None)
            self.assertEqual(ask.call_count,2)
        self.assertNotIn('unsafe',self.log.read_text())
        os.environ['NIGHT_CAST_REVIEW']='1'
        name=dict(rig='hover',name='Scribble',size='regular')
        desc=dict(design=self.job['prompt'])
        with patch.object(brief,'ask',side_effect=[name,desc]) as ask:
            spec=artist.casting(None,self.job,None)
        self.assertEqual(spec['rig'],'hover')
        self.assertEqual(json.loads(self.log.read_text())['selected'],'split')
        self.assertEqual(ask.call_args_list[0].args[2],ask.call_args_list[1].args[2])

    def test_either_half_can_decline_and_cannot_swap_anatomy(self):
        body=dict(rig='hover',name='Scribble')
        for answers in [[dict(rig='decline')],[body,dict(rig='decline')]]:
            with patch.object(brief,'ask',side_effect=answers):
                self.assertIsNone(brief.choose(None,self.job,form='split'))
        with patch.object(brief,'ask',side_effect=[body,dict(self.valid,rig='radial')]):
            with self.assertRaises(brief.FormatError):brief.choose(None,self.job,form='split')


if __name__=='__main__':unittest.main()
