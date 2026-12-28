"""Anatomy stays consistent from the studio portrait to motion cues."""
import json
import brief,direct

def check():
    count=0
    spec=dict(rig='biped',prompt='A tournament knight with silver gauntlets.')
    view='A pose. Hands relaxed in loose fists.'
    assert 'loose C' in brief.drawing(spec,view)
    assert 'loose C' not in brief.drawing(dict(spec,prompt='A robot with pincers.'),view)
    assert 'loose fists' in brief.drawing(spec,view,1)
    human=brief.drawing(dict(spec,prompt='A man in a tailored jacket.'),view)
    assert 'solid sculpted locks' in human and 'white space' in human
    robot=brief.drawing(dict(spec,prompt='A metal robot with pincers.'),view)
    assert 'hair' not in robot and 'pupils' not in robot
    assert 'slightly spread' in brief.drawing(spec,view,2)
    for variant in range(3):
        custom=brief.drawing(dict(spec,prompt='A robot with pincers.'),view,variant)
        assert not any(s in custom for s in ['fingers','loose fists','thumb'])
    for family,body in direct.BODY.items():
        spec=dict(rig=family,prompt="A violet animal with a tiny orange knit beanie.")
        notes=brief.drawing(spec,"Pose.",0)
        assert ("Fully clothed" in notes)==(family=="biped")
        if family in ("radial","serpent","hover","ray","crawler"):
            assert not any(x in notes.lower() for x in ("feet","wrists","hands"))
        for name in direct.ACTIONS:
            cue=direct.cue("fixture",dict(spec=spec,aux=dict(pairs=4)),name,0)
            if family in ("hover","serpent","ray","radial"):
                assert "stride" not in cue["prompt"].lower() and "the character runs" not in cue["prompt"].lower()
            if family=="radial":
                for number in (0,21,22,23,24):
                    c=direct.cue("octo",dict(spec=spec),name,number)
                    assert c["loop_pose"]==(name not in ("fall","glide","down"))
                    assert "fixed eye-level" in c["prompt"] and "tracks the center" not in c["prompt"]
                    if name in ("left","right"):
                        assert "reach sideways" in c["prompt"]
                    if name=="reload" or name.startswith(("reload_","carry_")):
                        prop="rifle" if name=="reload" else name.split("_")[-1]
                        assert direct.PROPS[direct.GUNS.index(prop)] in c["prompt"]
                        if name.startswith("reload"):
                            assert "prop below the eyes" in c["prompt"]
            if family=="ray":
                bird=direct.cue("bird",dict(spec=dict(spec,winged=True,prompt="A colorful kingfisher bird.")),name,0)
                assert "manta" not in bird["prompt"] and "fins" not in bird["prompt"]
            if family in ("hover","serpent","ray") and name=="stop":
                assert cue["loop_pose"] and "stride" not in cue["prompt"].lower()
            count+=1
    bad=json.dumps(dict(high_level_description="An octopus in a tunic",
        compositional_deconstruction=dict(background="white",
            elements=[dict(type="obj",desc="Bright orange boots on human legs.")])) )
    doc=json.loads(brief.enriched(bad,"A violet octopus with a red beanie.","radial"))
    top=doc['high_level_description']
    assert "violet" in top and "red beanie" in top
    assert "tunic" not in str(doc) and "boots" not in str(doc)
    assert "tentacles" in str(doc)
    kept=brief.enriched(bad,"An octopus in a tunic and bright orange boots on human legs.","radial")
    assert "tunic" in kept
    import crawler_brief
    natural='A blue lobster with six walking legs and a copper diving lamp on its back.'
    lobster=dict(rig='crawler',pairs=3,original=natural,prompt=natural)
    for raised in (False,True):
        angle=crawler_brief.pose(lobster,'low standing insect',above=raised)
        note=brief.drawing(lobster,angle)
        assert 'fur' not in note and 'tufts' not in note and 'short, thick attachment' in note
        assert 'three evenly spaced' in note and 'open crescent pincers' in note
        assert ('48 degrees above' in note)==raised
    soft=brief.drawing(dict(lobster,prompt='A fuzzy lobster with a floating orb.'),'')
    assert 'tufts' in soft and 'thick attachment' not in soft
    print("Checked direction for",count,"actions and",len(direct.BODY),"body types")

if __name__=="__main__":check()
