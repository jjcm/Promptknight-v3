"""Choose support legs separately from raised forelimbs before drawing.

No model imports. The reference artist and subsequent rig fit share this
decision, even when the model's expanded caption invents a different count.
"""
import re

_CRUSTACEAN=re.compile(r'\b(?:crabs?|lobsters?|crayfish|crawfish|crawdads?|langoustines?)\b',re.I)
_NO_CLAWS=re.compile(
    r'\b(?:clawless|pincerless|(?:claw|pincer)[ -]free)\b|'
    r'\b(?:without|no|lacks?|missing|minus)\s+(?:(?:any|its|both|front|large|big|raised|visible)\s+)*'
    r'(?:pincers?|claws?|chelae?|chelipeds?)\b',re.I)
_PINCERS=re.compile(r'\b(?:pincers?|chelae?|chelipeds?)\b',re.I)
_COUNT=re.compile(r'\b(six|eight|ten|6|8|10)[ -]*(?:(?:thick|short|long|tiny|chunky|slim|bent|jointed|walking|spindly|mechanical)[ -]+)*legs?(?:ged)?\b',re.I)
_ARACHNID=re.compile(r'\b(?:spider|arachnid|tarantula|scorpion)s?\b',re.I)


COUNTS={3:('six','three'),4:('eight','four'),5:('ten','five')}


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
    return bool(spec.get('original')) and not _COUNT.search(spec['original'])


def requested(spec):
    if spec.get('rig')!='crawler' or spec.get('pairs') not in COUNTS:return False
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


def refine(original,design):
    # Only correct newly invented occlusion. The original request, which
    # may deliberately cover a face, remains unchanged in the receipt.
    if not clear_brim(original):return design
    def place(m):
        if m[0].lower().split()[0] in ('hides','covers','shades'):return 'sits high above the eyes'
        if m[0].lower().split()[0] in ('hiding','covering','obscuring','concealing'):return 'sitting high above the eyes'
        return 'high on the crown, clear of the eyes'
    return _OVER_EYE.sub(place,design)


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
    if requested(spec):
        count+=(' A separate pair of large, open crescent pincers in front, held above the ground. '
                'Clear white space under both raised claws and between them and the walking legs.')
        view=view.replace('low standing insect','low standing character')
    if requested(spec) and clear_brim(spec.get('original') or ''):
        count+=' Headwear perched high on the top of the shell behind the eyes. Both eyes fully visible in front.'
    return count+' '+view+' '+count
