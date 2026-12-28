"""Repeatable close-ups of the Beacon Hill cargo and individual landmark commissions."""
from math import pi
from subjects import GROUPS, plots, root, camera


def plot(kind, edition=None):
    return next(p for p in plots() if p[5] == kind and (edition is None or p[-1] == edition))


def crates():
    x, y, z, radius, _, k, e = plot(11)
    for j in range(3):
        bearing = 1.49 + .48 + (2*j+1)*pi/3
        scene = (x, y, z, radius, bearing, k, e)
        u = (radius - 400)*.72
        for view, a, b, fov in [
            ("group",(-418,192,283),(2,0,93),56),
            ("top",(-95,-117,319),(0,-83,89),54),
            ("strap",(-196,-167,205),(0,-83,103),48),
            ("edge",(-241,-259,161),(0,-73,105),49),
            ("over",(-212,89,395),(0,64,178 if j != 1 else 118),60),
        ]:
            shift = lambda p:(u+p[0],p[1],p[2])
            yield camera("case%d_%s"%(j,view), scene, shift(a), shift(b), fov)


def crew():
    for group in ("rain","fall","lodge","perch","iron","copper","antler","warden"):
        k,e,frames = GROUPS[group]
        for label,at,aim,fov in frames:
            yield camera(f"{group}_{label}",plot(k,e),at,aim,fov)
    for k,group,views in [
        (11,"beacon",[
            ("light",(1240,-1104,1480),(0,0,1210),51),
            ("mid",(-1170,460,650),(0,0,840),53),
            ("door",(611,224,197),(0,0,256),52),
            ("high",(-2420,1310,2510),(0,0,732),56),
            ("lantern",(-580,514,1210),(0,0,1230),52)]),
        (41,"count",[
            ("horns",(610,-160,735),(-825,0,1060),88),
            ("glass",(-1735,-385,525),(-885,0,1000),80),
            ("hearth",(-1015,-310,155),(-1390,-15,298),71),
            ("books",(-1190,-325,175),(-1190,-465,106),67),
            ("balance",(-942,72,163),(-1030,190,139),64)]),
        (47,"skiff",[
            ("roof",(1050,-1970,770),(-45,-1180,548),62),
            ("loft",(415,-1170,530),(-210,-1180,573),80),
            ("tools",(-150,-1320,166),(159,-1090,121),63)]),
        (44,"silks",[
            ("portal",(825,2800,180),(690,1590,210),58),
            ("entry",(704,1800,155),(655,1150,156),69),
            ("loft",(439,1180,183),(982,1370,174),78)]),
        (63,"sweets",[
            ("house",(2045,1022,524),(148,43,431),61),
            ("store",(1448,-395,223),(511,-92,273),68),
            ("sweet",(338,124,173),(118,-90,169),74),
            ("porch",(990,427,541),(327,-230,526),63),
            ("roof",(1423,-760,973),(106,70,570),70)]),
        (64,"glaze",[
            ("tiles",(1690,-80,205),(510,0,262),62),
            ("jars",(300,-74,154),(310,245,136),65),
            ("street",(1530,828,427),(381,-7,294),65),
            ("roof",(1060,-815,956),(126,13,531),60)]),
        (66,"cut",[
            ("front",(1740,-90,205),(480,31,336),64),
            ("pearls",(457,-68,146),(45,65,149),84),
            ("shell",(367,188,150),(12,-166,104),91),
            ("patio",(120,-270,495),(320,80,389),67),
            ("house",(1520,1320,1020),(0,115,342),66),
            ("crown",(623,-103,920),(0,154,801),61)]),
        (54,"braid",[
            ("span",(3032,434,281),(0,0,893),70),
            ("slope",(1672,-2214,713),(56,0,776),74),
            ("dwarf",(1288,102,230),(210,250,1240),64),
            ("rock",(1440,1184,772),(71,533,897),56)]),
    ]:
        for label, at, aim, fov in views:
            yield camera(f"{group}_{label}",plot(k),at,aim,fov)


def details():
    for kind, name, angles in [[31,"optic",[["glass",[870,1030,1720],[20,340,1300],52],["sky",[1770,1110,310],[-320,0,740],59],["wheel",[-675,228,850],[-240,80,935],64],["scale",[-92,-348,844],[-308,12,905],65],["inside",[-152,-350,868],[-370,108,1320],73],["door",[600,70,155],[-440,-50,245],78]]],[52,"petal",[["walk",[1560,-60,175],[-770,0,1380],91],["face",[510,-530,1490],[-580,0,1750],68],["crown",[340,-1150,2040],[-1010,-450,2320],54],["chest",[330,525,175],[-330,110,525],70],["back",[-2370,525,1490],[-1330,0,1700],67]]],[54,"strand",[["bridge",[5630,720,1180],[805,100,1550],65],["shoulder",[3480,-975,2560],[1260,-330,2480],51],["underside",[2515,279,389],[990,120,2090],72],["saddle",[2060,920,3640],[951,253,2820],67],["loop",[3950,2330,2020],[1270,154,1720],62],["skyline",[7140,-1580,2930],[90,140,1670],51]]],[44,"miraj",[["shop",[705,2550,156],[723,1560,220],61],["sign",[700,2110,299],[696,1600,323],55],["awning",[572,1860,163],[700,1570,268],67],["carpets",[805,1123,176],[740,1556,148],82],["high",[720,2360,804],[640,1498,216],65],["inside",[530,1470,176],[729,1100,164],87]]]]:
        place = plot(kind, 0 if kind == 52 else None)
        for label, eye, target, fov in angles:
            yield camera(name + '_' + label, place, eye, target, fov)


def write():
    folder = root / "Saved/Views"
    for label, shots in [("cargocheck",list(crates())), ("guild317",list(crew())), ("details317",list(details()))]:
        assert len(shots)==len(set(x.split(",")[0] for x in shots))
        (folder/(label+".csv")).write_text("\n".join(shots)+"\n")
        print(label,len(shots))


if __name__ == "__main__":
    write()
