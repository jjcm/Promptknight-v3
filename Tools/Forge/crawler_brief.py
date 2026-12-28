"""Choose support legs separately from raised forelimbs before drawing.

No model imports. The reference artist and subsequent rig fit share this
decision, even when the model's expanded caption invents a different count.
"""
import json
import os
import re

_CRUSTACEAN=re.compile(r'\b(?:crabs?|lobsters?|crayfish|crawfish|crawdads?|langoustines?)\b',re.I)
_NO_CLAWS=re.compile(
    r'\b(?:clawless|pincerless|(?:claw|pincer)[ -]free)\b|'
    r'\b(?:without|no|lacks?|missing|minus)\s+(?:(?:any|its|both|front|large|big|raised|visible)\s+)*'
    r'(?:pincers?|claws?|chelae?|chelipeds?)\b',re.I)
_PINCERS=re.compile(r'\b(?:pincers?|chelae?|chelipeds?)\b',re.I)
_COUNT=re.compile(r'\b(six|eight|ten|6|8|10)[ -]*(?:(?:thick|short|long|tiny|chunky|slim|bent|jointed|walking|spindly|mechanical)[ -]+)*legs?(?:ged)?\b',re.I)
_ARACHNID=re.compile(r'\b(?:spider|arachnid|tarantula|scorpion)s?\b',re.I)


COUNTS={2:('four','two'),3:('six','three'),4:('eight','four'),5:('ten','five')}


def four_feet(spec):
    """Offline opt-in only. Earlier clients require six or more walking feet."""
    key=spec.get('id','')
    text=spec.get('original','')
    return bool(key and os.environ.get('NIGHT_STUDY_FOREARMS')==key and
        re.search(r'\bmantis\b',text,re.I) and
        re.search(r'\b(?:four|4)(?:[ -]+\w+){0,2}[ -]+walking[ -]+legs\b',text,re.I) and
        re.search(r'\b(?:two|2)(?:[ -]+\w+){0,4}[ -]+(?:forelegs|forearms)\b',text,re.I))


def pairs(original,design):
    # Avoid using the costume to override an explicit body plan.
    count=_COUNT.search(original)
    if not count:
        if _CRUSTACEAN.search(original) and not _ARACHNID.search(original):return 3
        count=_COUNT.search(design)
    if count:
        return next(n for n,(word,_) in COUNTS.items() if count[1].lower() in (str(2*n),word))
    return 4 if _ARACHNID.search(original+' '+design) else 3


def flexible(spec):
    # A player's requested leg count is binding. Otherwise the model
    # may have drawn a different number of feet under the shell.
    return bool(spec.get('original')) and spec.get('pairs')!=2 and not _COUNT.search(spec['original'])


def requested(spec):
    if spec.get('rig')!='crawler' or spec.get('pairs') not in COUNTS:return False
    if spec['pairs']==2:return four_feet(spec)
    original=spec.get('original') or ''
    if _COUNT.search(original) and pairs(original,'')!=spec['pairs']:return False
    text=spec.get('original') or spec.get('prompt','')
    if _NO_CLAWS.search(text):return False
    return bool(_PINCERS.search(text) or (
        _CRUSTACEAN.search(text) and not re.search(r'\b(?:horseshoe[ -]crab|slipper[ -]lobster)\b',text,re.I)))


_HEADWEAR=re.compile(r'\b(?:berets?|hats?|caps?|beanies?|bonnets?|crowns?|turbans?|tiaras?|fedoras?|sombreros?|top hats?|brims?)\b',re.I)
_EYE_CHOICE=re.compile(
    r'\b(?:eyepatch|eye[ -]?patch|pirate|monocle|cyclops|blindfold|blind|squinting|winking|wink|'
    r'goggles|shades|sunglasses|helmet|mask|visor|bandages?|eyeless|one[ -]?eyed|single[ -]?eyed|'
    r'(?:low|drooping|floppy|pulled[ -]down|broad)[ -](?:brim(?:med)?|hat|cap))\b|'
    r'\b(?:eyes?|eyelids?)\b.*\b(?:hidden|covered|shut|closed|obscured|missing|under)\b|'
    r'\b(?:one|1|single|across|no|without|hiding|hides?|obscures?|covers?|covering|over|down|closed|missing|concealed)'
    r'(?:[ -]+\w+){0,4}[ -]+eyes?\b',re.I)
_OVER_EYE=re.compile(
    r'\b(?:over|across|obscuring|covering|concealing|hiding|covers|hides|shades)'
    r'(?: (?:its|their|the|either|both|one|his|her|left|right|of|a|single)){0,4} eyes?\b',re.I)


def clear_brim(original):
    return bool(_HEADWEAR.search(original) and not (_EYE_CHOICE.search(original) or _OVER_EYE.search(original)))


_FOOTWEAR=r'(?:shoe|boot|sneaker|loafer|trainer|slipper|trouser|pant|sock|sandal|heel|human leg)s?'
_EXTRA=re.compile(r'\b(?:'+_FOOTWEAR+r'|footwear|bipedal|humanoid|anthropomorphic)\b',re.I)
_DRESS=re.compile(r'\b(?:suits?|tux(?:edos?)?|jackets?|business|tailcoats?|blazers?|waistcoats?|ties?)\b',re.I)
_PHRASE=re.compile(
    r'(?:,?\s+(?:and|with|wearing|on)\s+|,\s*|\b)'
    r'(?:(?:a pair of|its|two|matching|polished|shiny|black|navy|white|dark|formal|dress|red|'
    r'small|tiny|leather|brown|patent|oxford|clad|stylish|fitted|tailored)\s+)*'+_FOOTWEAR+r'\b',re.I)


def shell_outfit(original):
    """A dressed shell is still a crustacean unless a human form was requested."""
    return bool(_CRUSTACEAN.search(original) and _DRESS.search(original) and
                not (_EXTRA.search(original) or _NO_CLAWS.search(original)))


def refine(original,design,*,reference=False):
    if not reference and shell_outfit(original):
        design=_PHRASE.sub('',design)
    # Only correct newly invented occlusion. The original request, which
    # may deliberately cover a face, remains unchanged in the receipt.
    if not clear_brim(original):return design
    def place(m):
        if m[0].lower().split()[0] in ('hides','covers','shades'):return 'sits high above the eyes'
        if m[0].lower().split()[0] in ('hiding','covering','obscuring','concealing'):return 'sitting high above the eyes'
        return 'high on the crown, clear of the eyes'
    return _OVER_EYE.sub(place,design)


def shell_caption(spec,caption,*,plate=1):
    """Keep the requested number of legs clear of a jacket and raised claws."""
    original=spec.get('original','')
    if (not isinstance(caption,str) or not requested(spec) or not shell_outfit(original)
            or not (_EXTRA.search(caption) or _COUNT.search(original))):return caption
    try:doc=json.loads(caption)
    except ValueError:return caption
    if not isinstance(doc,dict):return caption
    count,side=COUNTS[spec['pairs']]
    # A head-on pose hides the rear row and can invent extra pairs in depth.
    # Change the camera on the same three illustrations, without extra calls.
    angle=(45,62,74)[(plate-1)%3]
    view=(f'Oblique view from {angle} degrees above. Centered, facing straight towards the bottom '
          'of the image, back towards the top. Full body with generous white margins. ')
    # A red carapace with red-on-red stalks loses the pupils in the 3D
    # reconstruction. Keep the iris color. Do not override stylized eyes.
    eyes=''
    if (re.search(r'\b(?:stalk(?:ed)?[ -]eyes|eyes on (?:short |long |two )*stalks)\b',original,re.I)
            and not _EYE_CHOICE.search(original) and
            not re.search(r'\b(?:pupils?|pupilless|compound|glow\w*|blank|solid|luminous|'
                          r'opaque|visor|cover\w*|empty|blind|featureless|multiple|split|lens\w*)\b',original,re.I)):
        eyes=('Each eye stalk ends in a large round eye with a clearly visible dark pupil '
              'and a small white catchlight. Stout stalks sit well apart above the face. ')
    dress=(view+spec['prompt'].strip().rstrip('.')+
        f'. Exactly {count} walking legs. The left side of the horizontal shell has a fan of {side} '
        f'sturdy articulated legs. The right side has the matching fan of {side} legs. '
        'Large wedges of empty white space separate each pointed foot from its neighbors. '
        'Two raised open pincers reach forward beside the face towards the bottom of the image. '
        'Keep both claws ahead of the walking legs. The clothing is fitted directly to the shell. '+eyes+
        'Polished stylized 3D toy with soft diffuse illumination on white.')
    # Keep light, camera and composition. A second object description can
    # re-introduce boots even when they were removed from the summary.
    doc['high_level_description']=view+f'{count.capitalize()} walking legs and two raised pincers. '+eyes+spec['prompt']
    compose=doc.get('compositional_deconstruction',{})
    if isinstance(compose,dict):
        obj=next((x for x in compose.get('elements',[]) if isinstance(x,dict) and
                  x.get('type')=='obj'),dict(type='obj'))
        compose['elements']=[dict(obj,desc=dress)]
    return json.dumps(doc,ensure_ascii=False)


def pose(spec,view,*,above=False):
    feet,side=COUNTS[spec['pairs']]
    if above:
        # A near frontal view exposes the far row of feet and the join
        # behind the claws on long, heavily foreshortened crustaceans.
        view=("View from 48 degrees above, facing straight towards the animal. "
              "The head is close to the lower edge of the picture, body extending straight back towards the top. "
              "Both left and right rows of legs are equally visible, reaching far beyond the sides of the body. "
              "Individual pointed feet rest on one level, bright white space between each tip. "
              "All limbs visible in full, attached to the torso by thick joints.")
    count=f'Exactly {feet} individual walking legs, {side} evenly spaced on each side.'
    if spec['pairs']==2 and requested(spec):
        # The remaining limbs are an elevated pair, not extra supports.
        angle=55 if above else 37
        return (count+' A single low, broad praying mantis with a compact head facing forward, '
                'two short, thick curved forearms held in the air ahead of its face in a wide symmetric guard. '
                'Both elbows out, tips curving inward, empty white space around each forearm. '
                'Left and right front feet to the sides well behind the forearms, two back feet farther back. '
                'All four feet reach far beyond the body on one level. '
                f'Three-quarter overhead view from {angle} degrees above, front and center, '
                'head near the lower edge and tail pointing to the upper edge. '+count)
    if requested(spec):
        count+=(' A separate pair of large, open crescent pincers in front, held above the ground. '
                'Clear white space under both raised claws and between them and the walking legs.')
        if shell_outfit(spec.get('original','')):
            count+=(' The jacket fits directly over the horizontal shell. Wide gap below its belly. '
                    'Only the lateral pointed tips of the crustacean legs touch the ground.')
        view=view.replace('low standing insect','low standing character')
    if requested(spec) and clear_brim(spec.get('original') or ''):
        count+=' Headwear perched high on the top of the shell behind the eyes. Both eyes fully visible in front.'
    return count+' '+view+' '+count
