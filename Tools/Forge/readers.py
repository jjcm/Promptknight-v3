"""One detector per landmark layout. Individual skins fine-tune in private."""
FAMILIES=dict(biped='people',quadruped='paws2',ray='wings',radial='coils',hexapod='legs6',arachnid='legs8',hover='hover',serpent='serpent')

def family(spec):
    key=spec['rig']
    if key=='crawler':
        key={2:'hexapod',3:'hexapod',4:'arachnid',5:'arachnid'}[spec['pairs']]
    return FAMILIES[key]
