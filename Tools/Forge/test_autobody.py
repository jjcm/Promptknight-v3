"""Lock down the automatic rig choice at the local and model boundaries."""
import json
import unittest
from unittest.mock import patch

import brief
import courier
import flight_cues


class AutomaticBody(unittest.TestCase):
    def setUp(self):
        self.job = dict(id='p' + 'a' * 32, prompt='A six-legged field cricket with a satchel.')

    def test_legacy_body_never_reaches_the_classifier(self):
        for legacy in ('biped', 'radial', 'unknown', None, {'invalid': 'field'}):
            job = dict(self.job, rig=legacy)
            self.assertEqual(courier.spec(job), dict(self.job, rig='auto'))
            answer = dict(rig='crawler', name='Fennel', design=self.job['prompt'])
            with patch.object(brief, 'ask', return_value=answer) as ask:
                cast = brief.choose(None, job)
            self.assertEqual((cast['rig'], cast['pairs']), ('crawler', 3))
            self.assertEqual(ask.call_count, 1)
            self.assertEqual(ask.call_args[0][1], brief.INSTRUCTIONS)
            self.assertEqual(ask.call_args[0][2], [
                dict(type='text', text='Character description: "' + self.job['prompt'] + '"')])

    def test_natural_winged_insects_use_the_flight_skeleton(self):
        for subject in ('a blue moth with the word "LUNA" on its wings','An orange butterfly.','A moth, golden spots'):
            answer=dict(rig='biped',name='Luna',design=subject+' with two human arms.')
            with patch.object(brief,'ask',return_value=answer):
                cast=brief.choose(None,dict(self.job,prompt=subject))
            self.assertEqual((cast['rig'],cast['winged']),('ray',True))
            direction=flight_cues.direction(cast,'run','','')
            self.assertIn('thorax',direction)
            self.assertNotIn('wrist',direction)
            desc=brief.drawing(cast,'tail stretched straight backward')
            self.assertIn(subject,desc)
            self.assertIn('scalloped fan',desc)
            self.assertNotIn('human arms',desc)
            self.assertNotIn('tail stretched',desc)
            if 'LUNA' in subject:self.assertNotIn('props, lettering',desc)
        for other in ('an upright humanoid moth with wings','a moth knight','a moth with folded wings',
                      'a kid wearing butterfly wings','a robot styled like a moth','a flightless moth',
                      'Butterfly with six walking legs','a butterfly tattoo', 'A black moth with two arms'):
            self.assertFalse(brief.natural_insect(other),other)

    def test_wing_and_costume_rules_respect_references_and_declines(self):
        for subject in ('A furry moth','A person dressed as a hot dog'):
            with patch.object(brief,'ask',return_value=dict(rig='biped',name='Sample',design=subject)):
                cast=brief.choose(None,dict(self.job,prompt=subject),reference=object())
            self.assertEqual(cast['prompt'],subject)
            with patch.object(brief,'ask',return_value=dict(rig='decline')):
                self.assertIsNone(brief.choose(None,dict(self.job,prompt=subject)))

    def test_costume_preserves_wearer_and_working_space(self):
        subject='A woman in a hot-dog costume with red shoes'
        with patch.object(brief,'ask',return_value=dict(rig='hover',name='Summer',design=subject)):
            cast=brief.choose(None,dict(self.job,prompt=subject))
        self.assertEqual(cast['rig'],'biped')
        caption=brief.drawing(cast,'')
        for phrase in ('red shoes','human wearer','arms project outside','shoulders'):
            self.assertIn(phrase,caption)
        for other in ('A sausage dog','A walking hot dog','A cat in a hot dog suit','A person holding a hot dog',
                      'A person in a beanie eating a hot dog', 'A woman wearing a hotdog T-shirt'):
            self.assertFalse(brief.food_costume(other))

    def test_walking_bird_retains_a_single_pair_of_wings(self):
        text='A red chicken walking on two yellow feet with very short rounded feathered wings and a golden beak.'
        job=dict(self.job,prompt=text)
        with patch.object(brief,'ask',return_value=dict(rig='biped',name='Red',design=text)):
            cast=brief.choose(None,job)
            same=brief.choose(None,job,reference=object())
        self.assertTrue(cast['prompt'].endswith(brief.WING_SHAPE))
        self.assertFalse(same['prompt'].endswith(brief.WING_SHAPE))
        for i in range(3):
            prompt=brief.drawing(cast,'Hands relaxed in loose fists.',i)
            self.assertIn('feather tips',prompt)
            self.assertNotRegex(prompt,r'(?i)\b(?:arms?|hands?|fingers?|thumbs?|fists?)\b(?!-painted)')
        doc=dict(high_level_description='An anthropomorphic bird with arms',
                 compositional_deconstruction=dict(elements=[dict(type='obj',desc='Two hands with thumbs')]))
        caption=json.loads(brief.enriched(json.dumps(doc),cast['prompt'],'biped'))
        self.assertIn('feather tips',caption['high_level_description'])
        self.assertNotIn('thumbs',json.dumps(caption))
        for alternative in ('A flying chicken with little wings','A duck with tiny wings and long arms',
                            'An owl with no small wings','A human with small wings',
                            'A helmet on a duck with short wings','Two short chicken wings',
                            'A penguin with tiny wings, wearing blue gloves','A rooster with folded short wings'):
            self.assertFalse(brief.short_wings(alternative),alternative)

    def test_reference_is_forwarded_without_legacy_preferences(self):
        ref = object()
        job = dict(self.job, prompt='A corgi carrying a satchel.', rig='hover')
        response = dict(rig='quadruped', name='Pip', design=job['prompt'])
        with patch.object(brief, 'ask', return_value=response) as ask:
            result = brief.choose(None, job, reference=ref)
        self.assertEqual(result['rig'], 'quadruped')
        self.assertEqual(ask.call_args[0][2][-1], dict(type='image', image=ref))
        self.assertIn('Determine anatomy', ask.call_args[0][1])

    def test_no_manual_fallback_for_unusable_answers(self):
        job = dict(self.job, rig='biped')
        with patch.object(brief, 'ask', return_value={'rig':'decline'}):
            self.assertIsNone(brief.choose(None, job))
        with patch.object(brief, 'ask', return_value={'rig':'arbitrary'}):
            with self.assertRaises(ValueError):
                brief.choose(None, job)

    def test_walking_mascot_keeps_limb_context(self):
        for description in ('A refrigerator with two chunky arms and two legs.',
                            'A two-legged egg with two little wings.',
                            'An astronaut penguin standing on two orange feet.'):
            job=dict(self.job,prompt=description,rig='hover')
            answer=dict(rig='biped',name='Scout',design=description)
            with patch.object(brief,'ask',return_value=answer) as ask:
                self.assertEqual(brief.choose(None,job)['rig'],'biped')
                self.assertIn('leg count',ask.call_args.args[1])
        for description in ('A floating cloud without two legs.','Rig biped.',
                            'A flying bat with two legs tucked in.','An orange machine.'):
            self.assertEqual(brief.stance_note(description),'')

    def test_walking_object_resolves_a_contradictory_label(self):
        request='A refrigerator with two chunky arms and two legs.'
        description='A refrigerator with two padded arms. It stands on two sturdy legs without wheels.'
        job=dict(self.job,prompt=request,rig='hover')
        answer=dict(rig='hover',name='Minty',design=description)
        with patch.object(brief,'ask',return_value=answer):
            result=brief.choose(None,job)
        self.assertEqual((result['rig'],result['height']),('biped',178))
        for original in ('A refrigerator with two legs.', 'Two arms. Rig biped.', 'Two arms and legs.',
                         'A hovering robot with two legs and two arms.'):
            self.assertFalse(brief.walking_object(original,description))
        self.assertFalse(brief.walking_object(request,'A floating box with two arms.'))

    def test_four_hooves_in_a_tuxedo(self):
        text='A tall giraffe in a tuxedo with four long legs ending in black hooves.'
        request=dict(self.job,prompt=text,rig='hover')
        design='A giraffe in a suit standing on four long legs. No visible weapons.'
        answer=dict(rig='biped',name='Giraffe',design=design)
        with patch.object(brief,'ask',return_value=answer):
            self.assertEqual(brief.choose(None,request)['rig'],'quadruped')
        self.assertTrue(brief.four_legs('A centaur, chestnut horse body on four hooves.'))
        self.assertTrue(brief.four_legs('A 4-legged dog.'))
        view=brief.CASTING['quadruped']
        self.assertIn('hooves',brief.animal_view(text,view))
        self.assertNotIn('paws',brief.animal_view(text,view))
        self.assertEqual(view,brief.animal_view('A wolf with paws and a tiny horse pendant',view))
        for bad in ('A mantis with four walking legs and forearms.',
                    'A person riding a horse with four legs.', 'A machine without four feet.',
                    'Two legs instead of four legs.', 'A floating spider with four legs.'):
            self.assertFalse(brief.four_legs(bad))

    def test_helmet_contrast_respects_references_and_custom_faces(self):
        text='A penguin astronaut in a white suit with a clear bubble helmet.'
        desc=text+' Dark alert eyes. No weapons or tools.'
        job=dict(self.job,prompt=text)
        answer=dict(rig='biped',name='Plume',design=desc)
        with patch.object(brief,'ask',return_value=answer):
            user=brief.choose(None,job,reference=object())
            implicit=brief.choose(None,job)
        self.assertEqual(user['prompt'],desc)
        self.assertEqual(implicit['original'],text)
        self.assertTrue(implicit['prompt'].startswith(desc))
        self.assertIn('natural beak',implicit['prompt'])
        self.assertIn('catchlight',implicit['prompt'])
        for other in ('An owl with a clear visor.', 'A puffin in a see-through flight helmet.'):
            self.assertIn('natural beak',brief.clear_helmet(other,other))
        for other in (text.replace('clear','opaque'),text.replace('penguin','human'),
                      text+' A custom blue bill.',text+' No eyes.',text+' Red plumage.',
                      text+' A single eye.',text+' A blindfold.',text+' Closed eyes.',
                      text+' A helmet decorated with penguin stickers.',text+' A black face.',
                      text+' A cyclops.',text+' A pitch-black head.',text+' A beakless bird.'):
            self.assertEqual(brief.clear_helmet(other,other),other)
        for alt in (desc+' No visible beak.', desc+' One eye.', desc+' Eyeless.',
                    desc.replace('clear','frosted'),desc+' Empty suit.'):
            self.assertEqual(brief.clear_helmet(text,alt),alt)

    def test_prefer_the_right_face_only_for_supported_anatomy(self):
        original='A penguin with a transparent helmet.'
        revised=brief.clear_helmet(original,original)
        self.assertEqual(brief.clear_helmet(original,revised),revised)
        self.assertTrue(brief.beaked_visor(original,revised))
        bird=dict(rig='biped',original=original,prompt=revised)
        self.assertIn('clear beak',brief.rank_focus(bird))
        for other in ('Someone with an owl in a clear helmet.', 'A pilot carrying a penguin and a clear visor.',
                      'An empty transparent helmet painted with a penguin.', 'A robotic owl in a clear visor.'):
            self.assertFalse(brief.beaked_visor(other,other))
        self.assertFalse(brief.beaked_visor(original,original.replace('penguin','owl')))
        chest='A centaur with four hooves, a human upper torso and two arms.'
        horse=dict(rig='quadruped',original=chest,prompt=chest)
        self.assertIn('human head',brief.rank_focus(horse))
        for variant in (dict(horse,rig='biped'),dict(horse,original=chest+' Horse-headed.'),
                        dict(bird,original=original+' Opaque visor.'),dict(bird,rig='ray')):
            self.assertEqual(brief.rank_focus(variant),'')

    def test_exotic_material_requires_evidence(self):
        original='A floating jellyfish with two big pearl eyes.'
        design='A jellyfish with a soft translucent glow and two pearl eyes.'
        self.assertIn('opaque satin',brief.solid_material(original,design))
        self.assertEqual(brief.solid_material('A translucent bell.',design),design)
        answer=dict(rig='hover',name='Dot',design=design)
        with patch.object(brief,'ask',return_value=answer):
            result=brief.choose(None,dict(self.job,prompt='A floating jellyfish.'),reference=object())
        self.assertEqual(result['prompt'],design)

    def test_centaur_requires_its_human_torso_and_four_hooves(self):
        text='A centaur with a horse body on four hooves and a human upper body with two arms.'
        request=dict(self.job,prompt=text)
        with patch.object(brief,'ask',return_value=dict(rig='biped',name='Crest',design=text)):
            result=brief.choose(None,request)
        self.assertEqual(result['rig'],'quadruped')
        self.assertIn('human upper torso',brief.animal_view(result['prompt'],'Side view.'))
        for other in ('A horse with four hooves and a saddle.', 'A winged centaur in flight.',
                      'A centaur with four hooves and a dragon upper body.'):
            self.assertEqual(brief.animal_view(other,'Side view.'),'Side view.')


    def test_centaur_hands_use_the_prompt_first(self):
        hero='A centaur on four hooves with a human torso and two arms'
        for text in (hero,hero.replace('two','2'),hero.upper()):
            self.assertTrue(brief.human_centaur(text))
            self.assertIn('wrist',brief.animal_view(text,''))
            self.assertNotIn('gauntlet',brief.animal_view(text,''))
            for material in ('silver armor','gilt armour'):
                self.assertIn('gauntlet',brief.animal_view(text+' in '+material,''))
        for detail in ('mittens and gloves','wooden prosthetics','folded arms',
                       'gauntlets','hooks','claws','wide sleeves','amputee','open hands'):
            self.assertEqual(brief.centaur_arms(hero+' with '+detail),brief.CENTAUR)
        for detail in ('wearing a mask','with a helmet','with a horse head'):
            self.assertNotIn('wrist',brief.animal_view(hero+' '+detail,''))

    def test_center_the_human_form_on_a_classical_centaur(self):
        prompt='A centaur with four hooves and a human upper body with two arms.'
        base=brief.CASTING['quadruped']+'Near side view.'
        result=brief.animal_view(prompt,base)
        self.assertIn('single human head',result)
        self.assertIn('Near side view.',result)
        self.assertNotIn('game animal',result)
        sample=dict(high_level_description='A centaur',
                    compositional_deconstruction=dict(elements=[dict(type='obj',desc='Bronze armor')]))
        data=json.loads(brief.enriched(json.dumps(sample),prompt,'quadruped'))
        self.assertIn('single human head',data['high_level_description'])
        detail=data['compositional_deconstruction']['elements'][0]['desc']
        self.assertIn('single human head',detail)
        self.assertIn('Bronze armor',detail)
        for other in (prompt+' Dragon head.',prompt+' Wearing a mask.',prompt+' Faceless.',
                      prompt+' Horse-headed.',prompt.replace('two arms','six arms')):
            self.assertFalse(brief.human_centaur(other))
            self.assertNotIn('single human head',brief.animal_view(other,base))


if __name__ == '__main__':
    unittest.main()
