"""Matched shots, fail-closed summaries and raw motion checks. CPU only."""
import contextlib
import hashlib
import copy
import json
from pathlib import Path
import tempfile
import sys
import unittest

HERE=Path(__file__).resolve().parent
sys.path[:0]=[str(HERE),str(HERE.parent/'Forge')]

import crawler_lens as bench
import lens_report as report
import lens_rescue as rescue
import lens_sprint as sprint


def actor(n):
    return dict(spec=dict(rig='crawler',prompt='Test animal.'),
                aux=dict(pairs=n//2,feet=['pad'+str(i+1) for i in range(n)]))


def case(feet):
    takes=[]
    for action in bench.ACTIONS:
        for mode in report.MODES:
            if action not in bench.LOOPS and mode=='locked_return':continue
            v=dict(action=action,mode=mode,seed=bench.ACTIONS.index(action),
                   feet=feet,frames=124,front_px=3.,side_px=5.,weighted=1.,
                   clip=0,zoom=0,lost=0,weak=0,suspect=False)
            if action in bench.TRAVEL:
                v.update(issues=[],motion=dict(source_cm=dict(lift=4.,sweep=7.),
                         cut_cm=dict(lift=5.,sweep=15.),cycle_error=.15,
                         height_cm=90.,footfalls=5,cycle_s=.61))
            takes.append(v)
    return dict(v=1,reader=str(feet)*64,camera='a'*64,takes=takes)


class CameraPair(unittest.TestCase):
    def test_script_supports_only_walking_animals(self):
        for count in (6,8,10):
            for a in bench.ACTIONS:
                line=bench.locked(actor(count),a)
                self.assertIn(str(count)+' distinct color-marked feet',line)
                self.assertNotIn('pincer',line.lower())
                if a.startswith(('carry_','reload_')):self.assertIn('upper back',line)
        for rig in (actor(4),actor(6),actor(8),actor(10)):
            pairs=rig['aux']['pairs']
            if pairs==3:rig['aux']['feet'].pop()
            if pairs==4:rig['aux']['claws']={'sockets':['R','L']}
            if pairs==5:rig['spec']['rig']='biped'
            with self.assertRaises(ValueError):bench.locked(rig,'walk')

    def test_same_plate_and_seed_between_arms(self):
        for a in bench.ACTIONS:
            trials=bench.matrix('bug',actor(8),a)
            original,alt=trials[:2]
            def diff(a,b):
                return a.keys()^b.keys()|{k for k in a.keys()&b.keys() if a[k]!=b[k]}
            self.assertEqual(diff(original,alt),{'name','prompt'})
            if a in bench.LOOPS:
                self.assertEqual(diff(alt,trials[2]),{'name','loop_pose'})
                self.assertTrue(trials[2]['loop_pose'])
            else:self.assertEqual(len(trials),2)

    def setUp(self):
        self.cases={slug:case(n) for slug,n in report.PAIRS.items()}
        self.takes=self.cases['velvet']['takes']

    def test_equal_actions_and_weighted_denominators(self):
        pairs=report.summarize(self.cases)
        r=pairs['all']['direction']
        self.assertEqual(r['both_pass'],24)
        self.assertEqual(r['locked']['frames'],124*24)
        self.assertEqual(r['original']['pad_frames'],124*12*(8+6))
        self.assertEqual(r['original']['strides'],10)
        self.assertEqual(pairs['all']['end_frame']['both_pass'],14)
        self.assertEqual(pairs['scarab']['combined']['both_pass'],7)

    def test_reports_wins_and_losses_instead_of_best_of_two(self):
        self.takes[0]['suspect']=True
        self.takes[4]['suspect']=True
        r=report.summarize(self.cases)['velvet']['direction']
        self.assertEqual((r['cleared'],r['regressed'],r['both_pass']),(1,1,10))

    def test_synthetic_stride_cannot_rescue_a_stationary_source(self):
        t=self.takes[1]
        t['motion']['source_cm']['lift']=.1
        with self.assertRaises(ValueError):report.summarize(self.cases)
        t['issues']=['still']
        r=report.summarize(self.cases)['all']['direction']
        self.assertEqual((r['regressed'],r['locked']['still']),(1,1))

    def test_missing_extra_or_changed_seed(self):
        saved=self.takes.pop()
        with self.assertRaises(ValueError):report.summarize(self.cases)
        self.takes.extend((saved,saved))
        with self.assertRaises(ValueError):report.summarize(self.cases)
        self.takes.pop()
        self.takes[2]['seed']+=1
        with self.assertRaises(ValueError):report.summarize(self.cases)

    def test_no_truncated_motion_or_impossible_counts(self):
        for key,bad in [('frames',123),('front_px',float('nan')),('feet',10),('lost',1),
                        ('weak',1),('zoom',125),('clip',-1),('seed',True)]:
            t=self.takes[1]
            original=t[key]
            t[key]=bad
            with self.assertRaises(ValueError):report.summarize(self.cases)
            t[key]=original

    def test_equal_or_missing_tracking_receipt(self):
        self.cases['scarab']['reader']=self.cases['velvet']['reader']
        with self.assertRaises(ValueError):report.summarize(self.cases)
        self.cases['scarab']['reader']=''
        with self.assertRaises(ValueError):report.summarize(self.cases)


class Sprint(unittest.TestCase):
    def setUp(self):
        self.ref=case(8)
        original=next(t for t in self.ref['takes'] if t['action']=='sprint')
        self.trial=dict(self.ref,takes=[])
        self.book={}
        for label,i,mode,seed in sprint.pairs('velvet'):
            self.book[label]=hashlib.sha256(label.encode()).hexdigest()
            film=hashlib.sha256((label+'-clip').encode()).hexdigest()
            self.trial['takes'].append(dict(copy.deepcopy(original),mode=mode,pair=i,
                                            seed=seed,label=label,movie=film))

    def compare(self,movies=None,seeds=None):
        return sprint.matched('velvet',self.trial,self.book,self.ref,
                              set(movies or []),set(seeds or []))

    def test_only_the_sprint_prompt_changes(self):
        import direct
        seen=set()
        for slug,feet in report.PAIRS.items():
            takes=list(sprint.slate('bug',actor(feet),slug))
            self.assertEqual(len(takes),24)
            for i in range(sprint.TRIALS):
                a,b=takes[2*i:2*i+2]
                if i%2:a,b=b,a
                self.assertEqual(a.keys(),b.keys())
                self.assertEqual({k for k in a if a[k]!=b[k]},{'name','prompt'})
                self.assertEqual(b['prompt'],bench.locked(actor(feet),'sprint'))
                self.assertEqual(b['prompt'],direct.cue('bug',actor(feet),'sprint',0,local_steps=4)['prompt'])
                self.assertNotIn(a['seed'],seen)
                seen.add(a['seed'])

    def test_requires_unaltered_and_unique_footage(self):
        original=self.trial
        t=original['takes'][0]
        with self.assertRaises(ValueError):self.compare([t['movie']])
        with self.assertRaises(ValueError):self.compare(seeds=[t['seed']])
        with self.assertRaises(ValueError):
            self.trial=dict(original,takes=original['takes'][1:])
            self.compare()
        for field,value in dict(label='other',pair=False,seed=42,mode='locked',
                                movie=original['takes'][1]['movie'],action='walk').items():
            with self.subTest(field=field):
                self.trial=copy.deepcopy(original)
                self.trial['takes'][0][field]=value
                with self.assertRaises(ValueError):self.compare()
        self.trial=dict(original,reader='f'*64)
        with self.assertRaises(ValueError):self.compare()

    def test_motion_and_loss_checks_override_the_win_count(self):
        self.trial['takes'].reverse()
        group=self.compare()
        self.assertEqual(len(group),12)
        self.assertFalse(sprint.assess(group)['supports_change'])
        for a,b in group[:4]:
            self.assertEqual((a['mode'],b['mode']),('original','locked'))
            self.assertEqual(a['seed'],b['seed'])
            a['suspect']=True
        self.assertTrue(sprint.assess(group)['supports_change'])
        self.assertFalse(sprint.assess(group[:-1])['supports_change'])
        for _,b in group:b['weighted']=7.
        self.assertFalse(sprint.assess(group)['supports_change'])
        for _,b in group:b['weighted']=1.
        group[0][1]['clip']=1
        self.assertFalse(sprint.assess(group)['supports_change'])
        group[0][1]['clip']=0
        for _,b in group[-2:]:b['motion']['footfalls']=1
        stats=sprint.assess(group)
        self.assertEqual((stats['cleared'],stats['regressed']),(4,2))
        self.assertFalse(stats['supports_change'])
        self.assertFalse(group[-1][1]['suspect'])


class Recipe(unittest.TestCase):
    def setUp(self):
        t=tempfile.TemporaryDirectory()
        self.addCleanup(t.cleanup)
        self.root=Path(t.name).resolve()
        self.base=self.root/'fixtures'
        self.confirm=self.base/'confirm'

    def save(self,folder,slug,item,steps):
        d=folder/slug
        d.mkdir(parents=True,exist_ok=True)
        f=d/'results.json'
        f.write_text(json.dumps(item))
        movies={a+s:str(steps)*64 for a in bench.ACTIONS for s in ('','_v31','_v32')
                if s!='_v32' or a in bench.LOOPS}
        (d/'recipe.json').write_text(json.dumps(dict(v=1,fixture=slug,steps=steps,
                  results=bench.digest(f),movies=movies)))

    def populate(self):
        for folder,n in ((self.base,2),(self.confirm,4)):
            for slug,feet in report.PAIRS.items():
                self.save(folder,slug,case(feet),n)

    def test_pairs_independent_samples_without_retraining(self):
        self.populate()
        v=case(8)
        v['takes'][4]['suspect']=True
        self.save(self.confirm,'velvet',v,4)
        sums=report.compare(self.base)
        self.assertEqual(sums['two_to_four']['locked']['regressed'],1)
        self.assertEqual(sums['two_to_four']['original']['both_pass'],24)
        self.assertEqual(sums['four']['all']['direction']['regressed'],1)
        self.assertEqual(sums['two']['all']['direction']['regressed'],0)

    def test_wrong_recipe_reader_plan_or_take_denied(self):
        self.populate()
        for field in ['reader','camera','seed','height','steps','file','movie']:
            with self.subTest(field=field):
                v=case(8)
                if field in ('reader','camera'):v[field]='e'*64
                if field=='seed':
                    for t in v['takes']:t['seed']+=1
                if field=='height':
                    for t in v['takes']:
                        if 'motion' in t:t['motion']['height_cm']+=1
                self.save(self.confirm,'velvet',v,2 if field=='steps' else 4)
                d=self.confirm/'velvet'
                if field=='file':(d/'results.json').write_text('{}')
                if field=='movie':
                    p=d/'recipe.json'
                    r=bench.read(p)
                    r['movies']['walk']='2'*64
                    p.write_text(json.dumps(r))
                with self.assertRaises(ValueError):report.compare(self.base)

    def test_copy_only_bound_reader_and_refuse_changed_inputs(self):
        self.base.mkdir()
        self.confirm.mkdir()
        for folder in (self.base,self.confirm):
            for receipt in ('plan.json','binding.json'):
                (folder/receipt).write_text('{}')
        rel=Path('Readers/legs8.pt')
        src=self.base/rel
        src.parent.mkdir()
        src.write_bytes(b'reader')
        row=dict(family='legs8',actor='unit',model=bench.digest(src),generator=109,
                 binding=bench.digest(self.base/'binding.json'))
        (self.base/'tracking.json').write_text(json.dumps(row))
        (self.base/'film.mp4').write_bytes(b'keep on original')
        with contextlib.chdir(self.confirm):
            def copy():bench.reuse_reader(self.base,'unit','velvet',109)
            with self.assertRaises(ValueError):bench.reuse_reader(self.base,'new','velvet',109)
            copy()
            self.assertFalse(Path('film.mp4').exists())
            self.assertEqual(rel.read_bytes(),src.read_bytes())
            copy()
            rel.write_bytes(b'different')
            with self.assertRaises(ValueError):copy()
            rel.write_bytes(src.read_bytes())
            Path('plan.json').write_text('{"k":3}')
            with self.assertRaises(ValueError):copy()
            Path('plan.json').write_text('{}')
            src.write_bytes(b'changed')
            with self.assertRaises(ValueError):copy()


class Rescue(unittest.TestCase):
    def setUp(self):
        d=tempfile.TemporaryDirectory()
        self.addCleanup(d.cleanup)
        self.root=Path(d.name).resolve()
        self.orig=self.root/'confirm'
        self.slug='velvet'
        self.subject=self.root/'rescue'/self.slug

    def shots(self,slug,misses):
        n=report.PAIRS[slug]
        folder=self.root/'rescue'/slug
        folder.mkdir(parents=True,exist_ok=True)
        base=case(n)
        Recipe.save(self,self.orig,slug,base,4)
        before=copy.deepcopy(next(t for t in base['takes'] if 'motion' in t))
        sheets=[]
        for run in rescue.REPEATS:
            row=[]
            for action in rescue.MOVES:
                t=copy.deepcopy(before)
                t.update(action=action,run=run,seed=rescue.seed(slug,run,action))
                if action in misses:t.update(clip=14,issues=['edge'])
                row.append(t)
            sheets.append(row)
        primary=[t for group in sheets for t in group]
        requests={(n,a) for n,row in enumerate(sheets,1) for a in rescue.shortlist(row)}
        second=[]
        for n,a in sorted(requests):
            t=copy.deepcopy(before)
            t.update(action=a,run=n,seed=rescue.seed(slug,n,a),mode='locked')
            second.append(t)
        files={}
        for name,takes,version in [('first',primary,40),('second',second,50)]:
            manifest={}
            for t in takes:
                key=t['action']+'_v'+str(t['run']+version)
                manifest[key]=hashlib.sha256(key.encode()).hexdigest()
                t['movie']=hashlib.sha256((slug+key).encode()).hexdigest()
            files[name+'.json']=manifest
            if takes:files[name+'-results.json']=dict(base,takes=takes)
        self.persist(slug,files)
        return files

    def persist(self,slug,files):
        d=self.root/'rescue'/slug
        for name,item in files.items():(d/name).write_text(json.dumps(item))
        (d/'verified.json').write_text(json.dumps(dict(v=1,steps=4,fixture=slug,limit=2,
                               files={k:bench.digest(d/k) for k in files})))

    def test_new_cues_match_seed_plate_motion_and_budget(self):
        for slug,feet in report.PAIRS.items():
            for n in rescue.REPEATS:
                for a in rescue.MOVES:
                    old,new=(rescue.cue_for('bug',actor(feet),slug,n,a,b) for b in (False,True))
                    self.assertEqual({k for k in old if old[k]!=new[k]},{'name','prompt'})
                    self.assertFalse(new['loop_pose'])
                    self.assertEqual(new['seed'],rescue.seed(slug,n,a))
                    self.assertIn(str(feet)+' distinct',new['prompt'])
        self.assertEqual(42,len({rescue.seed(s,n,a) for s in report.PAIRS for n in rescue.REPEATS for a in rescue.MOVES}))

    def test_no_good_take_is_ever_spent_again(self):
        self.shots('velvet',[])
        self.shots('scarab',['walk','right','crouch_walk','run'])
        r=rescue.report(self.root)
        self.assertEqual(r['by_fixture']['velvet']['tried'],0)
        self.assertEqual(r['total']['tried'],6)
        self.assertEqual(r['total']['selected_retakes'],6)
        self.assertEqual(r['total']['passed_before'],30)
        self.assertEqual(r['total']['passed_after'],36)
        self.assertEqual(r['total']['regressed'],0)
        self.assertEqual(r['unseen_actions']['primary']['takes'],12)
        self.assertEqual(set(r['by_action']),set(rescue.MOVES))
        for k in ('tried','passed_before','passed_after'):
            self.assertEqual(sum(x[k] for x in r['by_action'].values()),r['total'][k])
        self.assertTrue(all(x['count']==6 for x in r['by_action'].values()))

    def test_dont_replace_green_or_trade_contact_for_missed_joints(self):
        files=self.shots(self.slug,['walk'])
        first=next(t for t in files['first-results.json']['takes'] if t['action']=='walk')
        alt=files['second-results.json']['takes'][0]
        self.assertTrue(rescue.adopt(first,alt))
        for update in (dict(issues=['lost']),dict(suspect=True),dict(side_px=9.),dict(weighted=9.),
                       dict(motion=dict(alt['motion'],footfalls=1))):
            self.assertFalse(rescue.adopt(first,dict(alt,**update)))
        self.assertFalse(rescue.adopt(alt,alt))
        with self.assertRaises(ValueError):rescue.adopt(first,dict(alt,seed=5))

    def test_reject_changed_or_cherry_picked_slates(self):
        files=self.shots(self.slug,['run'])
        for why in ['missing','duplicate','reader','seed','same film','drop one','label','changed verdict','wrong height','stray file']:
            with self.subTest(why=why):
                data=copy.deepcopy(files)
                first=data['first-results.json']['takes']
                row=data['second-results.json']['takes'][0]
                if why=='missing':first.pop()
                if why=='duplicate':first[1]=first[0]
                if why=='reader':data['first-results.json']['reader']='e'*64
                if why=='seed':row['seed']+=1
                if why=='same film':row['movie']=first[0]['movie']
                if why=='drop one':data['second.json'].pop('run_v51')
                if why=='label':row['mode']='original'
                if why=='changed verdict':row['clip']=60
                if why=='wrong height':first[0]['motion']['height_cm']+=.5
                if why=='stray file':data['foo.json']=[]
                self.persist(self.slug,data)
                with self.assertRaises(ValueError):rescue.validate(self.root,self.slug)
        self.persist(self.slug,files)
        (self.subject/'first-results.json').write_text('{}')
        with self.assertRaises(ValueError):rescue.validate(self.root,self.slug)


if __name__=='__main__':unittest.main()
