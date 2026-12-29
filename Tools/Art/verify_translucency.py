"""NIGHT_ART=Art/verify_translucency.py bash Tools/ue.sh assets

Run in the editor. Inspect the saved game materials, including overrides
from separate shader passes, before shipping with the volume disabled.
"""
import unreal as u


def inspect():
    seen = set()
    tested = set()
    unknown = []
    for asset in u.EditorAssetLibrary.list_assets("/Game", recursive=True, include_folder=False):
        info = u.EditorAssetLibrary.find_asset_data(asset)
        if str(info.asset_class_path.asset_name) not in {"Material", "MaterialInstanceConstant"}:
            continue
        mat = info.get_asset()
        if not mat:
            raise RuntimeError("Material could not be loaded " + asset)
        if isinstance(mat, u.MaterialInstanceConstant):
            overrides = mat.get_editor_property("base_property_overrides")
            if any(overrides.get_editor_property("override_" + key) for key in ("shading_model", "blend_mode")):
                unknown.append(asset)
            continue
        seen.add(mat.get_name())
        if mat.get_editor_property("material_domain") != u.MaterialDomain.MD_SURFACE:
            continue
        blend = mat.get_editor_property("blend_mode")
        if blend in (u.BlendMode.BLEND_OPAQUE, u.BlendMode.BLEND_MASKED):
            continue
        lighting = mat.get_editor_property("shading_model")
        if lighting != u.MaterialShadingModel.MSM_UNLIT:
            unknown.append(asset)
        tested.add(mat.get_name())
        u.log(f"PromptKnight translucency   {mat.get_name()}   {blend}   {lighting}")
    required = {"M_Add", "M_Glass", "M_Tide", "M_Fire", "M_Ward", "M_SquallRain", "M_SquallVeil"}
    if required - tested:
        raise RuntimeError("Missing game materials " + str(sorted(required - tested)))
    if unknown:
        raise RuntimeError("Review lighting before disabling r.TranslucencyLightingVolume " + str(unknown))
    u.log(f"PromptKnight volume check passed   {len(tested)} unlit surfaces   {len(seen)} materials")


inspect()
