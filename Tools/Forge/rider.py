"""Dismounted references for an on-foot character posed on a bicycle or motorcycle."""
import re

RIDE=re.compile(
    r'\b(?:riding on|rides?|riding|on|seated on|sitting (?:on|astride)|astride|pedal(?:l?ing|s)) '
    r'(?:(?:his|her|their|a|an|the|its|my|our) )?(?P<item>(?:[a-z-]+ ){0,4}?(?:motorcycle|motorbike|bike|bicycle))\b',re.I)
EXCLUDE=re.compile(
    r'\b(?:never|no|not|without|motor|dirt bike|motorized|electric|e-bike|quad bike|'
    r'exercise bike|tandem|unicycle|wheelchair|statue|print|patch|badge|'
    r'pattern|logo|graphic|emblem|wheel(?:s)? for feet|bike legs|attached to|fused to)\b',re.I)
BIRD=re.compile(r'\b(?:crane|puffin|goose|duck|heron|pelican|ostrich|kiwi|penguin|parrot|gull|toucan|stork|rooster|pigeon|crow)\b',re.I)
ARMS=re.compile(r'\b(?:hands?|arms?|fingers?|gloves?|robot|android|human|person|man|woman|costume)\b',re.I)


def alternative(spec):
    """Stay inside the existing candidate budget. Keep the first drawing intact."""
    if spec.get('rig')!='biped':return
    text=' '.join(spec.get('original','').strip().split())
    if EXCLUDE.search(text):return
    action=RIDE.search(text)
    if not action or not text[:action.start()].strip():return
    item=action['item']
    # Keep the caster's reviewed description. Extract the colours and
    # clothing of the character. Leave handlebar, saddle and pedal details
    # out of the capture cue so they cannot be drawn across the hands.
    design=spec.get('prompt','')
    omit=r'\b(?:seat|seated|pedals?|handlebars?|riding|wheels?|saddle|tires?|motorcycle|motorbike|bike|bicycle)\b'
    parts=re.split(r'(?<=[.!?]) +',RIDE.sub('',design))
    body=' '.join(x for x in parts if not re.search(omit,x,re.I)).strip(' ,.')
    before=text[:action.start()]
    if len(body)<3 or not re.search('[a-zA-Z]',body):body=before.strip(' ,.')
    if not re.search('[a-zA-Z]{3}',body):return
    if re.search(r'\b(?:motorbike|motorcycle)\b',item,re.I):
        # An engine drawn between the feet can swallow the leg gap.
        # Keep the rider and their machine in the same design at toy scale.
        prompt=(body+'. Full body standing upright, boots apart, arms loosely spread. '
                f'A miniature model of the {item} is mounted on the rider’s back, behind the shoulders. '
                'Matching enamel fuel tank badge on the chest. Empty hands, whole fingers visible. '
                'Only the two boots touch the floor. Plain white gaps around both arms and legs.')
        return dict(spec,prompt=prompt)
    prompt=(body+'. Standing upright on two feet, ready to walk, soles flat on the same floor. '
            f'A compact folded {item} is secured high on the back like a hiking pack. '
            'A tiny wheel motif on the chest matches the pack. The entire pack stays behind the '
            'shoulders, well above the waist. Both feet and both grips are completely free. '
            'Plain white space between the feet and between the arms and hips.')
    if BIRD.search(before) and BIRD.search(body) and not ARMS.search(text):
        import brief
        prompt=prompt.replace('both grips','both wing tips').replace('the arms','the wings')+' '+brief.WING_SHAPE
    return dict(spec,prompt=prompt)
