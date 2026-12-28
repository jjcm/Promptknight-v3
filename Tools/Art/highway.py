"""Copy the road survey of Lantern Shoals into Source/PromptsNight/NightPaving.inl.

archipelago.py owns POI and LINKS. This reads both without running it, ranks every link and writes
the table from which NightPaving.cpp draws the same centrelines again. Nothing on the island moves,
and no binary asset is opened. Run it from the project folder whenever LINKS or POI change:

    python3 Tools/Art/highway.py            write the table and print the routes
    python3 Tools/Art/highway.py --check    fail if the table is out of step with the survey

A link is paved when it joins two neighbours on the coast circuit, or Lantern Plaza to a town on that
circuit. Everything else is a dirt lane: the tracks to Sun Citadel, the short cuts between two roads and
the spurs that end at a cove or an overlook.
"""
import argparse
import ast
import math
from pathlib import Path

ROOT=Path(__file__).resolve().parents[2]
SURVEY=ROOT/'Tools/Art/archipelago.py'
TABLE=ROOT/'Source/PromptsNight/NightPaving.inl'
# The coast circuit town by town, and the plaza that every spoke leaves.
CIRCUIT=(1,7,6,5,4,3,2,8)
HUB=0
HEAD='''// Tools/Art/highway.py copies the road survey out of Tools/Art/archipelago.py. Do not edit by hand.
// Towns and spline nodes are in metres, as they are there. NightPaving.cpp draws each link through
// its nodes with the same curve as roads(), so the pavement lies on the painted centrelines.
//   NIGHT_PAVING_TOWN(X,Y,Ring)                 the ten places, with the radius of the market ring
//   NIGHT_PAVING_NODE(X,Y)                      every node of every link, in the order of LINKS
//   NIGHT_PAVING_LINK(Rank,First,Count,From,To) one link. Rank 2 is the coast circuit, 1 a spoke from
//                                               Lantern Plaza and 0 a dirt lane. From and To are towns, or -1.
'''


def survey():
    """POI, NAMES and LINKS as archipelago.py writes them, without its imports or its noise fields."""
    found={}
    for node in ast.parse(SURVEY.read_text()).body:
        if isinstance(node,ast.Assign) and len(node.targets)==1 and isinstance(node.targets[0],ast.Name):
            if node.targets[0].id in ('POI','NAMES','LINKS'):
                found[node.targets[0].id]=ast.literal_eval(node.value)
    return found['POI'],found['NAMES'],found['LINKS']


def rank(link):
    a,b=link[0],link[-1]
    if not (isinstance(a,int) and isinstance(b,int)):return 0
    if a in CIRCUIT and b in CIRCUIT:
        apart=abs(CIRCUIT.index(a)-CIRCUIT.index(b))
        return 2 if apart in (1,len(CIRCUIT)-1) else 0
    return 1 if HUB in (a,b) and (a in CIRCUIT or b in CIRCUIT) else 0


def trace(points):
    """The curve of roads() in archipelago.py: one sample about every two metres."""
    nodes=[points[0]]+list(points)+[points[-1]]
    line=[]
    for j in range(len(points)-1):
        a,b,c,d=nodes[j:j+4]
        count=int(math.hypot(c[0]-b[0],c[1]-b[1])/2)+2
        for i in range(count):
            t=i/count
            line.append(tuple(.5*((2*b[k])+(-a[k]+c[k])*t+(2*a[k]-5*b[k]+4*c[k]-d[k])*t*t
                                  +(-a[k]+3*b[k]-3*c[k]+d[k])*t*t*t) for k in (0,1)))
    line.append(tuple(float(v) for v in points[-1]))
    return line


def length(line):
    return sum(math.hypot(q[0]-p[0],q[1]-p[1]) for p,q in zip(line,line[1:]))


def table(towns,links):
    num=lambda value:'%g'%value
    rows=['NIGHT_PAVING_TOWN(%s,%s,%s)'%tuple(map(num,town)) for town in towns]
    roads=[]
    first=0
    for link in links:
        for x,y in link['nodes']:rows.append('NIGHT_PAVING_NODE(%s,%s)'%(num(x),num(y)))
        roads.append('NIGHT_PAVING_LINK(%d,%d,%d,%d,%d)'%(link['rank'],first,len(link['nodes']),link['from'],link['to']))
        first+=len(link['nodes'])
    return HEAD+'\n'.join(rows+roads)+'\n'


def check(towns,links):
    """The paved links make one closed circuit with six spokes, and only ever meet in a town."""
    ring=[l for l in links if l['rank']==2]
    spokes=[l for l in links if l['rank']==1]
    pairs={frozenset((l['from'],l['to'])) for l in ring}
    wanted={frozenset((a,CIRCUIT[(i+1)%len(CIRCUIT)])) for i,a in enumerate(CIRCUIT)}
    assert len(ring)==len(CIRCUIT) and pairs==wanted,'The coast circuit is not closed'
    assert all(HUB in (l['from'],l['to']) for l in spokes) and spokes,'A spoke misses Lantern Plaza'
    # Twelve metres between two paved centrelines, once both are sixty metres clear of every town.
    cell=16.
    seen={}
    for index,link in enumerate(links):
        if not link['rank']:continue
        for x,y in link['line']:
            if min(math.hypot(x-tx,y-ty) for tx,ty,_ in towns)<60.:continue
            seen.setdefault((int(x//cell),int(y//cell)),[]).append((index,x,y))
    for (i,j),points in seen.items():
        for index,x,y in points:
            for u in (i-1,i,i+1):
                for v in (j-1,j,j+1):
                    for other,ox,oy in seen.get((u,v),()):
                        assert other==index or math.hypot(x-ox,y-oy)>=12.,(
                            'Two paved roads meet outside a town',index,other,round(x),round(y))


def main():
    parser=argparse.ArgumentParser(description=__doc__,formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--check',action='store_true')
    options=parser.parse_args()
    towns,names,drawn=survey()
    links=[]
    for link in drawn:
        nodes=[towns[p][:2] if isinstance(p,int) else tuple(p) for p in link]
        ends=[p if isinstance(p,int) else -1 for p in (link[0],link[-1])]
        links.append({'rank':rank(link),'nodes':nodes,'from':ends[0],'to':ends[1],'line':trace(nodes)})
    check(towns,links)
    data=table(towns,links)
    if options.check:
        assert TABLE.read_text()==data,'NightPaving.inl is out of step with archipelago.py. Run Tools/Art/highway.py.'
    else:TABLE.write_text(data)
    label=lambda town:names[town] if town>=0 else 'a junction'
    for tier,title in ((2,'Coast circuit'),(1,'Spokes'),(0,'Dirt lanes')):
        group=[l for l in links if l['rank']==tier]
        print('%s, %d links, %.2f km'%(title,len(group),sum(length(l['line']) for l in group)/1000.))
        for l in group:
            print('  %4d  %-15s to %-15s %7.0f m'%(links.index(l),label(l['from']),label(l['to']),length(l['line'])))


if __name__=='__main__':main()
