"""Local, per-job estimate of time remaining once Sabin starts work.

Use the measured rate of this recording. A resumed film batch has a new
warm-up even when its first visible count is larger than zero. Do not
count queue time or assume that an unknown future retake has happened.
"""
import statistics

def finish(kind,fraction):
    total={'biped':32,'radial':71,'quadruped':32,'crawler':38,
           'ray':32,'hover':27,'serpent':31}.get(kind,35)
    if fraction>=.985:return 9
    if fraction>=.967:return 16 if kind!='radial' else 22
    if fraction>=.936:return total-4
    return total

def cadence(steps):
    # Warm two-step H3 took 777.8 s over the 44 Honey Hare films.
    return {2:17.7,4:35.1}[steps]

def setup(stage,kind,adapt=True,shots=38,*,steps=4):
    # Includes capture warm-up, the tracking pass and the final edit.
    # Some skeletons require the full landmark training session.
    big=kind in ('crawler','quadruped','radial')
    track=162+(25 if kind=='radial' else 0)
    take=shots*cadence(steps)+95+track+finish(kind,.916)
    full=515 if big else 440
    warm=265 if big else 225
    teach=warm if adapt else full
    remaining=(('concept',145),('mesh',133),('rig',25),('samples',15),('reader',teach))
    for index,(name,_) in enumerate(remaining):
        if name==stage:return round(take+sum(t for _,t in remaining[index:]))

def batch(times,current,total,now,kind,*,steps=4):
    # Robust to the four-second polling interval and to a slow first
    # exposure loading H3. Never infer a rate from another session.
    history=[(current,now)]
    for state in reversed(times):
        if state.get('stage')!='video':break
        count=state['films']
        if count>=history[-1][0] or state['at']>=history[-1][1]:break
        history.append((count,state['at']))
        if len(history)>=14:break
    rates=[]
    for i,(count,t) in enumerate(history[:-1]):
        for prev,at in history[i+1:-1]:
            # Two-step H3 is commonly faster than the old 20 s floor.
            if count-prev>=3 and .55*cadence(steps)<(t-at)/(count-prev)<74.:
                rates.append((t-at)/(count-prev))
    step=statistics.median(rates) if rates else cadence(steps)
    warm=95 if current<total and len(history)==1 else 0
    return round((total-current)*step+warm+162+(25 if kind=='radial' else 0)+finish(kind,.916))
