"""Rebuild the river material in the plugin mount. Requires UE 5.8 Python editor."""
import unreal as u
from pathlib import Path

root = '/DreamDynamicWorld/Water'
name = 'M_DreamRiver'
lib = u.EditorAssetLibrary
g = u.MaterialEditingLibrary
prop = u.MaterialProperty
ty = u.CustomMaterialOutputType
key = root + '/' + name
m = lib.load_asset(key) if lib.does_asset_exist(key) else u.AssetToolsHelpers.get_asset_tools().create_asset(name,root,u.Material,u.MaterialFactoryNew())
if not m:
    raise RuntimeError(key)
# The actor CDO may already hold this package. Update our nodes in place.
existing = g.get_material_property_input_node(m, prop.MP_BASE_COLOR)
if existing and (not isinstance(existing,u.MaterialExpressionCustom) or
        existing.get_editor_property('description') != 'River optics and whitewater'):
    raise RuntimeError('Refusing to overwrite a different material')
m.set_editor_properties(dict(blend_mode=u.BlendMode.BLEND_TRANSLUCENT,
    translucency_lighting_mode=u.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING,
    two_sided=True, tangent_space_normal=True))

def node(cls,x,y,**params):
    if existing and cls!=u.MaterialExpressionConstant: return None
    v=g.create_material_expression(m,cls,x,y)
    if params: v.set_editor_properties(params)
    return v

def wire(n,p,channel=''):
    assert g.connect_material_property(n,channel,p),str(p)

def shader(title,code,y,inputs,outputs=()):
    pins=[]
    for label,_ in inputs:
        pin=u.CustomInput()
        pin.set_editor_property('input_name',label)
        pins.append(pin)
    outputs_list=[]
    for label,t in outputs:
        pin=u.CustomOutput()
        pin.set_editor_properties(dict(output_name=label,output_type=t))
        outputs_list.append(pin)
    if existing:
        channel = prop.MP_BASE_COLOR if outputs else prop.MP_WORLD_POSITION_OFFSET
        v = g.get_material_property_input_node(m,channel)
        assert v and v.get_editor_property('description') == title
        v.set_editor_property('code',code)
        return v
    v=node(u.MaterialExpressionCustom,-380,y,description=title,code=code,inputs=pins,
        additional_outputs=outputs_list,output_type=ty.CMOT_FLOAT3)
    for label,src in inputs:
        assert g.connect_material_expressions(src,'',v,label),label
    return v

pins=[(s,node(u.MaterialExpressionTextureCoordinate,-980,i*165,coordinate_index=i))
    for i,s in enumerate(['Chart','Flow','Hydraulics','Section'])]
pins.append(('Clock',node(u.MaterialExpressionTime,-980,660)))
wave=shader('Transport along the reach',"""
float phase=Hydraulics.y-.52*Clock;
float a=sin(7.32*phase+3.3*Chart.y+sin(6.29*Chart.y-Clock*1.3));
float b=sin(11.14*phase-4.6*Chart.y+1.58*sin(Clock*2.1+Chart.y*5.1));
float c=cos(15.3*phase+sin(Chart.y*8.6+phase*1.6));
float height=(a*1.65+b*.98+c*.67)*smoothstep(0.,1.25,length(Flow));
return float3(0,0,height*smoothstep(.0,.13,Section.x)*(1.+Hydraulics.x));
""",-350,pins)
wire(wave,prop.MP_WORLD_POSITION_OFFSET)
pins.extend([('Eye',node(u.MaterialExpressionCameraVectorWS,-980,830)),
             ('Mud',node(u.MaterialExpressionScalarParameter,-980,1010,parameter_name='Turbidity',default_value=0.))])
s=shader('River optics and whitewater',Path(__file__).with_name('Surface.hlsl').read_text(),10,pins,
    [('Coverage',ty.CMOT_FLOAT1),('SurfaceRoughness',ty.CMOT_FLOAT1),('WaveNormal',ty.CMOT_FLOAT3),('Glow',ty.CMOT_FLOAT3)])
wire(s,prop.MP_BASE_COLOR)
wire(s,prop.MP_NORMAL,'WaveNormal')
wire(s,prop.MP_ROUGHNESS,'SurfaceRoughness')
wire(s,prop.MP_EMISSIVE_COLOR,'Glow')
wire(s,prop.MP_OPACITY,'Coverage')
if not g.get_material_property_input_node(m,prop.MP_SPECULAR):
    wire(node(u.MaterialExpressionConstant,-180,560,r=.24),prop.MP_SPECULAR)
errors=g.recompile_material(m)
if errors: raise RuntimeError(str(errors))
assert lib.save_loaded_asset(m,False)
u.log('DREAM_RIVER_MATERIAL_OK')
