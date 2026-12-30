"""Private hosted sketches, without network calls, weights or account secrets."""
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import Mock,patch

from PIL import Image
sys.path.insert(0,str(Path(__file__).resolve().parent))
import fal_sketch as service


def response(payload,status=200):
    res=Mock(status_code=status)
    res.__enter__=lambda s:s
    res.__exit__=lambda *args:None
    res.iter_content.return_value=[json.dumps(payload).encode()]
    return res


class Hosted(unittest.TestCase):
    def setUp(self):
        folder=tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder=Path(folder.name)
        self.subject=service.Artist("unused",self.folder)
        self.client=self.subject.session
        self.ticket='request-without-payment'
        uri=service.QUEUE+service.TEXT+'/requests/'+self.ticket
        self.meta=dict(request_id=self.ticket,status_url=uri+'/status',response_url=uri)
        self.client.post=Mock(return_value=response(self.meta))
        self.image=Image.new('RGB',(256,320),'teal')
        self.output={'images':[{'url':service.encoded(self.image)}]}
        self.client.get=Mock(side_effect=[response(dict(status='COMPLETED')),response(self.output)])

    def test_reuse_after_transport_interruption(self):
        self.client.get.side_effect=[KeyboardInterrupt(),response(dict(status='COMPLETED')),response(self.output)]
        render=lambda:self.subject.plate('one otter',[],256,320,55)
        with self.assertRaises(KeyboardInterrupt):render()
        self.assertEqual(render().size,(256,320))
        self.assertIsNotNone(render())
        self.client.post.assert_called_once()
        req=self.client.post.call_args
        self.assertEqual(req.args[0],service.QUEUE+service.TEXT)
        self.assertEqual(req.kwargs['headers']['X-Fal-Store-IO'],'0')
        self.assertFalse(req.kwargs['allow_redirects'])
        self.assertTrue(req.kwargs['json']['enable_safety_checker'])
        self.assertFalse(any('otter' in f.read_text() for f in self.folder.glob('*.json')))

    def test_reference_is_minimized(self):
        self.image.info["comment"]="private metadata"
        self.subject.plate('blue boots',[self.image],256,320,55,'A red hat')
        req=self.client.post.call_args
        self.assertEqual(req.args[0],service.QUEUE+service.EDIT)
        data=req.kwargs['json']
        self.assertIn('A red hat',data['prompt'])
        self.assertNotIn('request',data)
        self.assertEqual(data['image_url'],service.encoded(Image.new('RGB',(256,320),'teal')))

    def test_uncertain_submissions_are_not_billed_twice(self):
        self.client.post.side_effect=TimeoutError()
        with self.assertRaises(TimeoutError):self.subject.call(service.TEXT,{})
        with self.assertRaisesRegex(RuntimeError,'Unconfirmed'):self.subject.call(service.TEXT,{})
        self.client.post.assert_called_once()

    def test_urls_cannot_forward_auth(self):
        self.meta['response_url']='https://attacker.invalid/'+self.ticket
        self.client.post.return_value=response(self.meta)
        with self.assertRaisesRegex(ValueError,'provider'):self.subject.call(service.TEXT,{})
        self.client.get.assert_not_called()

    def test_cost_boundary_applies_before_dispatch(self):
        with patch.dict(service.LIMIT,art=1):
            self.subject.call(service.TEXT,{'seed':1})
            with self.assertRaisesRegex(ValueError,'budget'):self.subject.call(service.TEXT,{'seed':2})
            self.client.post.assert_called_once()
        with self.assertRaises(ValueError):self.subject.plate('hat',[],2080,128,55)

    def test_free_job_has_no_paid_credential(self):
        with patch.dict(service.os.environ,NIGHT_RAPID='0',NIGHT_FAL_OPERATOR='worker'):
            with self.assertRaisesRegex(RuntimeError,'rapid worker'):service.Artist.worker()


if __name__=='__main__':unittest.main()
