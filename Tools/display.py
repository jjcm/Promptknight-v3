"""Author the illumination of mechanical display eyes on rigid characters."""

from pathlib import Path
import unreal as u

here = (
    Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir())) / "Tools" / "Art"
)
exec(compile((here / "material_library.py").read_text(), "material_library.py", "exec"))

material("M_Display", two_sided=False, shading_model=u.MaterialShadingModel.MSM_UNLIT)
v = calc(
    """
float top=Look.z*Seam.r;
float bottom=1.-Look.z+top;
float side=min(Line.x,1.-Line.x);
float edge=min(1.12*side,min(Line.y-top,1.65*(bottom-Line.y)));
float2 offset=P-Look.xy*1.49;
float rise=exp(-dot(offset,offset)*10.);
float lines=cos(P.y*97.)*exp(-36.*fwidth(P.y));
float3 color=Eye*(.83+.96*rise+.037*lines);
return lerp(float3(.001,.002,.005),color,smoothstep(.011,.067,edge));
""",
    dict(
        P=node("TextureCoordinate", coordinate_index=0),
        Line=node("TextureCoordinate", coordinate_index=1),
        Seam=node("VertexColor"),
        Look=vector("Look", (0.0, 0.0, 0.0, 0.0)),
        Eye=vector("Eye", (0.16, 1.0, 0.79, 1.0)),
    ),
)
prop(v, "EMISSIVE_COLOR")
save()
