"""CPU checks for automatic handoff and preemption. Tensor tests use the AnyMove Python."""
from contextlib import chdir
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0,str(Path(__file__).resolve().parent))
import reader_plan
import reader_resume as resume
try:
    import torch
except ImportError:
    torch=None


class ShortMiss(unittest.TestCase):
    def setUp(self):
        temp=tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.enterContext(chdir(temp.name))
        self.paths=[Path(s) for s in ('00000_meta.json','00000_front.png','00000_side.png',
                    'labels.json','binding.json','request.json','creature.json','people.pt','network.py')]
        for path in self.paths:path.write_bytes(b'sample')
        self.plan=reader_plan.choose('people','auto')
        self.out=Path('people.training')
        self.files=[Path(f'{i:05d}_meta.json') for i in range(1728)]

    def handoff(self):
        stamp=resume.identity(Path.cwd(),self.paths[7],self.paths[:1],self.plan,1793,False,
                              [self.paths[6],self.paths[8]],('test',))
        return resume.ShortMiss(self.out,stamp,'people',self.plan,1793,1728)

    def report(self,early=True,family='people'):
        plan=reader_plan.choose(family,'auto')
        count=1728 if family=='people' else 2016
        n=2 if early else plan.main+plan.extra
        rows=[dict(epoch=i,means=dict(front=4. if early else 3.25,side=2.),p95=8.,
                   elapsed=25.*(i+1)) for i in range(n)]
        return dict(baseline=dict(front=5.,side=4.),initial_p95=9.,after=rows,count=count,
                    validation=(count+14)//15,family=family,schedule=vars(plan),selected=0,seed=1793,
                    passes=n,strict=False,floating_pivot=False,resumed_after=0,goal_met=False)

    def test_policy_scope(self):
        def eligible(**kw):
            args=dict(source=self.paths[7],out=self.out,files=self.files,policy='auto',
                      plan=self.plan,strict=False,floating=False,creature=self.paths[6])
            return resume.ShortMiss.eligible(**{**args,**kw})
        self.assertTrue(eligible())
        for change in (dict(source=Path('paws2.pt')),dict(policy='reference'),dict(policy='short'),
                       dict(strict=True),dict(floating=True),dict(creature=None),dict(files=self.files[:20]),
                       dict(out=Path('people.pt')),dict(files=self.files[::-1])):
            self.assertFalse(eligible(**change))
        self.paths[4].unlink()
        self.assertFalse(eligible())

    def test_valid_and_input_changes_preserve_full_fit(self):
        protected=[self.out.with_suffix(x) for x in ('.resume.json','.resumeA','.partial','.training')]
        for p in protected:p.write_bytes(b'full fit')
        for early in (False,True):
            self.handoff().save(self.report(early))
            self.assertTrue(self.handoff().route_to_full())
        for path in self.paths:
            path.write_bytes(b'changed')
            self.assertFalse(self.handoff().route_to_full(),path)
            path.write_bytes(b'sample')
        self.assertTrue(self.handoff().route_to_full())
        self.assertTrue(all(p.read_bytes()==b'full fit' for p in protected))
        coils=resume.ShortMiss(Path('coils.training'),'stamp','coils',reader_plan.choose('coils','auto'),1793,2016)
        coils.save(self.report(False,'coils'))
        self.assertTrue(coils.route_to_full())
        self.assertFalse(coils.measured(self.report(True,'coils')))

    def test_no_partial_handoff_or_mixed_receipts(self):
        handoff=self.handoff()
        old=self.report()
        handoff.save(old)
        atomic=resume.commit.write
        def interrupt(path,data):
            if path==handoff.receipt:raise InterruptedError()
            atomic(path,data)
        with patch.object(resume.commit,'write',side_effect=interrupt):
            with self.assertRaises(InterruptedError):handoff.save(self.report(False))
        self.assertFalse(handoff.route_to_full())
        for path in (handoff.report,handoff.receipt):
            for invalid in ('{','null','[]','{}','"'+'o'*70000+'"',None):
                handoff.save(old)
                if invalid is None:path.unlink()
                else:path.write_text(invalid)
                self.assertFalse(handoff.route_to_full())

    def test_reject_forged_or_partial_metrics_even_with_new_digest(self):
        handoff=self.handoff()
        handoff.save(self.report())
        for change in (dict(goal_met=True),dict(passes=3),dict(selected=1),dict(family='coils'),
                       dict(count=45),dict(schedule={}),dict(seed=42),dict(resumed_after=2),
                       dict(validation=0),dict(baseline=None),dict(floating_pivot=True),dict(strict=True),
                       dict(after=[]),dict(goal_met=0),dict(initial_p95=float('nan'))):
            self.assertFalse(handoff.measured({**self.report(),**change}))
        for row in (dict(epoch=0),dict(epoch=True),dict(elapsed=1),dict(p95=5.1),
                    dict(p95=float('inf')),dict(means={'front':2.}),dict(means={'front':2.,'side':3.})):
            report=self.report()
            report['after'][1].update(row)
            self.assertFalse(handoff.measured(report))
        # Recomputing the hash cannot turn a successful candidate into a
        # reason to skip. Recheck every score, including the best epoch.
        forged=self.report(False)
        forged['after'][2].update(means=dict(front=1.,side=1.),p95=2.)
        resume.commit.write(handoff.report,forged)
        proof=json.loads(handoff.receipt.read_bytes())
        proof['report']=resume.commit.digest(handoff.report)
        resume.commit.write(handoff.receipt,proof)
        self.assertFalse(handoff.route_to_full())


class Resume(unittest.TestCase):
    def setUp(self):
        folder=tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.enterContext(chdir(folder.name))
        self.plan=reader_plan.choose('people','reference')
        self.paths=[Path(s) for s in ('00000_meta.json','00000_front.png','00000_side.png',
                    'labels.json','binding.json','request.json','source.pt','network.py')]
        for path in self.paths:path.write_bytes(b'sample')

    def identity(self,seed=21):
        return resume.identity(Path.cwd(),Path('source.pt'),self.paths[:1],self.plan,
                    seed,False,[Path('network.py')],('test',))

    def journal(self):
        return resume.Journal(Path('reader.training'),self.identity(),self.plan)

    def test_actual_inputs_invalidate(self):
        initial=self.identity()
        self.assertNotEqual(initial,self.identity(22))
        for path in self.paths:
            path.write_bytes(b'altered')
            self.assertNotEqual(initial,self.identity(),path)
            path.write_bytes(b'sample')

    def test_unfinished_bad_or_wrong_files(self):
        scratch=Path('.reader.resumeB.stub.part')
        scratch.write_bytes(b'damaged')
        other=Path('.different.resumeB.stub.part')
        other.touch()
        job=self.journal()
        self.assertFalse(scratch.exists())
        self.assertTrue(other.exists())
        for bad in ('{','null','{}','{"slot": -1}','{"slot": false}'):
            job.ledger.write_text(bad)
            self.assertIsNone(job.read())
        job.files[0].write_bytes(b'bad data')
        job.ledger.write_text(json.dumps(dict(identity=job.stamp,slot=0,digest='0'*64)))
        self.assertIsNone(job.read())
        job.drop()
        self.assertFalse(job.ledger.exists())
        self.assertFalse(job.files[0].exists())

    @unittest.skipUnless(torch is not None,'Run with the tracking interpreter')
    def test_equivalent_after_two_restarts(self):
        from torch.utils.data import TensorDataset,DataLoader
        def setup():
            torch.manual_seed(53)
            model=torch.nn.Sequential(torch.nn.Linear(5,7),torch.nn.Dropout(.25),torch.nn.Linear(7,1))
            opt=torch.optim.AdamW(model.parameters(),lr=.001)
            samples=TensorDataset(torch.arange(25*5).float().view(25,5)/125.)
            data=DataLoader(samples,batch_size=4,shuffle=True,drop_last=True,
                num_workers=1,persistent_workers=True)
            return model,opt,data
        def run(steps,save=False):
            model,opt,data=setup()
            job=self.journal()
            state=job.read()
            history=[]
            if state:
                resume.restore(state,model,opt,data)
                history=state['history']
            for i in range(len(history),steps):
                for (x,) in data:
                    y=model(x)
                    opt.zero_grad()
                    y.square().mean().backward()
                    opt.step()
                history.append(dict(epoch=i,elapsed=i+1,means=dict(front=8.-i,side=4.),p95=15.-i))
                if save:job.save(model,opt,history)
            return model.state_dict(),opt.state_dict()['state'][0]['step'].item()
        with patch.object(resume.shutil,'disk_usage',return_value=type('Disk',(),dict(free=32<<30))()):
            first,steps=run(4)
            run(1,True)
            self.assertEqual(len(self.journal().read()['history']),1)
            self.paths[0].write_bytes(b'new input')
            self.assertIsNone(self.journal().read())
            self.paths[0].write_bytes(b'sample')
            run(2,True)
            self.assertEqual(len(self.journal().read()['history']),2)
            with patch.object(resume.commit,'write',side_effect=InterruptedError()):
                with self.assertRaises(InterruptedError):run(3,True)
            self.assertEqual(len(self.journal().read()['history']),2)
            last,n=run(4)
            self.assertEqual(steps,n)
            for name in first:self.assertTrue(torch.equal(first[name],last[name]),name)


if __name__=='__main__':
    os.environ['CUDA_VISIBLE_DEVICES']='-1'
    unittest.main()
