"""Author OpenClouds materials with the UE 5.9 editor Python commandlet."""
import os
from pathlib import Path
import sys
import unreal as u

sys.path.insert(0, str(Path(__file__).resolve().parent))
from cloud_shader import source

assets = u.EditorAssetLibrary
edit = u.MaterialEditingLibrary
tools = u.AssetToolsHelpers.get_asset_tools()
prop = u.MaterialProperty
unlit = u.MaterialShadingModel.MSM_UNLIT
registry = u.AssetRegistryHelpers.get_asset_registry()
registry.scan_paths_synchronous(['/OpenClouds'], force_rescan=True)


def wire(a, b, pin='', output=''):
    if not edit.connect_material_expressions(a, output, b, pin):
        raise RuntimeError(f'Cannot wire {a.get_name()} {output} to {b.get_name()} {pin}')
    return b


class Graph:
    def __init__(self, name, **settings):
        folder, label = (name if name.startswith('/') else '/OpenClouds/' + name).rsplit('/', 1)
        path = folder + '/' + label
        self.mat = (assets.load_asset(path) if assets.does_asset_exist(path) else
                    tools.create_asset(label, folder, u.Material, u.MaterialFactoryNew()))
        edit.delete_all_material_expressions(self.mat)
        self.mat.set_editor_properties(dict(float_precision_mode=u.MaterialFloatPrecisionMode.MFPM_FULL,
                                            **settings))
        self.y = 0

    def node(self, kind, **settings):
        expr = edit.create_material_expression(self.mat, getattr(u, 'MaterialExpression' + kind), -800, self.y)
        self.y += 185
        if settings:
            expr.set_editor_properties(settings)
        return expr

    def vec(self, key, *default):
        rgb = self.node('VectorParameter', parameter_name=key, default_value=u.LinearColor(*default))
        return wire(rgb, wire(rgb, self.node('AppendVector'), 'A'), 'B', 'A')

    def texture(self, name, path):
        tex = u.load_asset('/OpenClouds/' + path + '.' + path.split('/')[-1])
        if not tex:
            raise RuntimeError('Missing texture ' + path)
        return self.node('TextureObjectParameter', parameter_name=name, texture=tex,
                         sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)

    def shader(self, title, code, size=3, **inputs):
        names = []
        for name in inputs:
            item = u.CustomInput()
            item.set_editor_property('input_name', name)
            names.append(item)
        output = getattr(u.CustomMaterialOutputType, 'CMOT_FLOAT' + str(size))
        expr = self.node('Custom', description=title, code=code, inputs=names, output_type=output)
        for key, value in inputs.items():
            if isinstance(value, tuple):
                wire(value[0], expr, key, value[1])
            else:
                wire(value, expr, key)
        return expr

    def save(self, *connections):
        for node, slot in connections:
            if not edit.connect_material_property(node, '', slot):
                raise RuntimeError(str(slot))
        edit.layout_material_expressions(self.mat)
        edit.recompile_material(self.mat)
        if not assets.save_loaded_asset(self.mat, False):
            raise RuntimeError(self.mat.get_name())
        u.log('OpenClouds saved ' + self.mat.get_name())


def weather(g):
    return dict(Deck=g.vec('Deck',1.17,2.18,27,0.43), Optics=g.vec('Optics',1.4,0.97,0,0.22),
                Drift=g.vec('Drift',0,0,0,0), Flow=g.vec('Flow',0,0,0,0), Shape=g.vec('Shape',0,0,0.7,0),
                Cell=g.vec('Cell',0,0,0.22,0), Wind=g.vec('Wind',1,0,0,0), Precip=g.vec('Precip',0,0,0,0))


def scattering(g, bound, economy):
    # The defaults are the marine calibration. Phase.w turns on the step correction,
    # which returns blue skylight as emission. Grayscale would keep its red only.
    lighting = g.node('VolumetricAdvancedMaterialOutput', gray_scale_material=False,
                      ray_march_volume_shadow=not economy, multi_scattering_approximation_octave_count=1,
                      clamp_multi_scattering_contribution=False)
    wire(bound, lighting, 'ConservativeDensity')
    phase = g.vec('Phase',-0.58,0.19,0.25,0)
    repeat = g.vec('Repeat',0.72,0.34,0.43,0)
    for channel, pin in zip('xyz', ('PhaseG','PhaseG2','PhaseBlend')):
        wire(g.shader('Scattering ' + pin,'return Phase.' + channel + ';',1,Phase=phase),lighting,pin)
    wire(g.shader('Repeated scattering',source('Repeated'),1,Repeat=repeat),lighting,'MultiScatteringContribution')
    for channel, pin in zip('yz', ('MultiScatteringOcclusion','MultiScatteringEccentricity')):
        wire(g.shader(pin,'return Repeat.' + channel + ';',1,Repeat=repeat),lighting,pin)
    return phase, repeat


def albedo(g, medium, phase, repeat):
    return g.shader('Droplet albedo for this step',source('CloudAlbedo'),SampleData=medium,Phase=phase,Repeat=repeat)


def volume(economy=False):
    g = Graph('Native/M_CloudBeer' if economy else 'Native/M_CloudVolume', material_domain=u.MaterialDomain.MD_VOLUME,
              blend_mode=u.BlendMode.BLEND_ADDITIVE,used_with_volumetric_cloud=True)
    channels = weather(g)
    channels['Medium'] = g.vec('Medium',193,377,0,0)
    height = (g.node('CloudSampleAttribute'),'Altitude')
    medium = g.shader('Layered extinction and optical position',source('Volume'),HeightCm=height,
        WorldCm=g.node('WorldPosition'),Origin=g.vec('Origin',0,0,0,0),**channels,
        Field=g.texture('Field','Sky/T_Weather'),VolumeTex=g.texture('VolumeTex','Native/T_Vapour'))
    bound = g.shader('Empty altitude bands',source('Conservative'),HeightCm=height,
                     **{key:channels[key] for key in ('Deck','Optics','Precip','Medium')})
    phase, repeat = scattering(g,bound,economy)
    density = g.shader('Extinction per metre','return SampleData.xxx;',SampleData=medium)
    emission = g.shader('Lightning and diffuse fill',source('Diffuse'),SampleData=medium,
                        Transport=g.vec('Transport',0,0,0,0),Shape=channels['Shape'],Phase=phase,Repeat=repeat)
    g.save((albedo(g,medium,phase,repeat),prop.MP_BASE_COLOR),
           (density,prop.MP_SUBSURFACE_COLOR),(emission,prop.MP_EMISSIVE_COLOR))


def skydome(portable):
    g = Graph('Sky/M_SkyProjection' if portable else 'Native/M_Starfield', shading_model=unlit,
              is_sky=True,two_sided=True,cast_ray_traced_shadows=False)
    inputs = dict(ToEye=g.node('CameraVectorWS'),Field=g.texture('Field','Sky/T_Weather'),
                  Sky=g.vec('Sky',0,0,0,0),Sun=g.vec('Sun',0.6,0,0.8,1))
    if portable:
        inputs.update(weather(g),CameraCm=g.node('CameraPositionWS'),OriginCm=g.vec('OriginCm',0,0,0,0))
        sky = g.shader('Projected moving sky',source('Portable'),**inputs)
    else:
        sky = g.shader('Atmosphere and lunar sky',source('Celestial') + """
float arc = length(viewDir-towards);
// True size. A brighter disc would show the step where cloud rays stop early.
float solarDisc = saturate((0.004653-arc)/max(1.0e-5,fwidth(arc)))*Sun.w;
solarDisc *= View.RenderingReflectionCaptureMask>0.0 ? 0.0 : 1.0;
float haze = exp(-arc*9.5)*0.13*Sun.w;
float3 warmth = lerp(float3(1,0.92,0.75),float3(1,0.46,0.15),Sky.x);
return Air.rgb + nightLights + evening * float3(0.0018,0.004,0.012) + warmth*(solarDisc*8+haze);
""",Air=g.node('SkyAtmosphereViewLuminance'),**inputs)
    g.save((sky,prop.MP_EMISSIVE_COLOR))


def earth():
    # These nodes use the lights' angular diameters and atmosphere transmittance.
    # Unreal excludes the disks in reflection captures to avoid double specular.
    g = Graph('Native/M_EarthSky',shading_model=unlit,
              is_sky=True,two_sided=True,cast_ray_traced_shadows=False)
    sky = g.shader('Atmosphere with physical light disks',source('Stars') + """
return Air.rgb + SolarDisk.rgb + LunarDisk.rgb + above*evening*stars*float3(.028,.035,.040);
""",Air=g.node('SkyAtmosphereViewLuminance'),
        SolarDisk=g.node('SkyAtmosphereLightDiskLuminance',light_index=0),
        LunarDisk=g.node('SkyAtmosphereLightDiskLuminance',light_index=1),
        ToEye=g.node('CameraVectorWS'),Sky=g.vec('Sky',0,0,0,0),Sun=g.vec('Sun',0.6,0,0.8,1))
    g.save((sky,prop.MP_EMISSIVE_COLOR))


def meter():
    # Editor-only diffuse receptor for the HDR check. No ambient occlusion or specular.
    g = Graph('/Game/Diagnostics/M_GrayCard')
    g.save((g.node('Constant',r=.18),prop.MP_BASE_COLOR),
           (g.node('Constant',r=1),prop.MP_ROUGHNESS),
           (g.node('Constant',r=0),prop.MP_SPECULAR))


def deck(g):
    # The sky replaces this default with its generated field at runtime.
    return dict(SunField=g.texture('SunField','Sky/T_Weather'),Layer=g.vec('Layer',1200,450,1/12000,0.05),
                Rank=g.vec('Rank',0.3,0.34,0,0),OriginCm=g.vec('OriginCm',0,0,0,24))


def broken_volume(economy=False):
    g = Graph('Native/M_BrokenBeer' if economy else 'Native/M_BrokenVolume', material_domain=u.MaterialDomain.MD_VOLUME,
              blend_mode=u.BlendMode.BLEND_ADDITIVE,used_with_volumetric_cloud=True)
    height = (g.node('CloudSampleAttribute'),'Altitude')
    place = dict(HeightCm=height,WorldCm=g.node('WorldPosition'),**deck(g))
    medium = g.shader('Broken deck extinction',source('BrokenVolume'),
                      VolumeTex=g.texture('VolumeTex','Native/T_Vapour'),**place)
    bound = g.shader('Empty places in the deck',source('BrokenBand'),**place)
    phase, repeat = scattering(g,bound,economy)
    flash = g.shader('Lightning and diffuse fill',source('Diffuse'),SampleData=medium,
                     Transport=g.vec('Transport',0,0,0,0),Shape=g.vec('Shape',0,0,0.7,0),
                     Phase=phase,Repeat=repeat)
    g.save((albedo(g,medium,phase,repeat),prop.MP_BASE_COLOR),
           (g.shader('Extinction per metre','return SampleData.xxx;',SampleData=medium),prop.MP_SUBSURFACE_COLOR),
           (flash,prop.MP_EMISSIVE_COLOR))


def beams(window):
    # World position is exact at any distance but cannot enter the atlas. The
    # window maps one atlas tile and serves mobile forward and lit water.
    g = Graph('Sky/M_SunWindow' if window else 'Native/M_SunBeams',
              material_domain=u.MaterialDomain.MD_LIGHT_FUNCTION,
              **({'force_compatible_with_light_function_atlas': True} if window else {}))
    inputs = dict(Sun=g.vec('Sun',0.6,0,0.8,1),**deck(g))
    if window:
        inputs.pop('OriginCm')
        light = g.shader('Sun through a deck across one window',source('SunWindow'),
                         UV=g.node('TextureCoordinate'),Corner=g.vec('Corner',0,0,0,0),
                         AxisU=g.vec('AxisU',4096,0,0,0),AxisV=g.vec('AxisV',0,4096,0,0),**inputs)
    else:
        light = g.shader('Sun through a deck',source('SunBeams'),WorldCm=g.node('WorldPosition'),**inputs)
    g.save((light,prop.MP_EMISSIVE_COLOR))


def shafts(native):
    g = Graph('Native/M_SunShafts' if native else 'Sky/M_SunShafts',shading_model=unlit,two_sided=True,
              disable_depth_test=True,blend_mode=u.BlendMode.BLEND_TRANSLUCENT,
              cast_ray_traced_shadows=False,use_translucency_vertex_fog=False)
    beam = g.vec('Beam',6.9,6.3,5.3,1)
    ambient = g.vec('Ambient',0.2,0.3,0.4,0)
    if native:
        # Light at the ground after the atmosphere, and the mean sky around it.
        beam = g.shader('Sun below the atmosphere','return float4(Ground.rgb,Beam.a);',4,Beam=beam,
                        Ground=g.node('SkyAtmosphereLightIlluminanceOnGround',light_index=0))
        ambient = g.shader('Mean sky','return Air.rgb;',Air=g.node('SkyAtmosphereDistantLightScatteredLuminance'))
    integral = g.shader('Sunlit haze to first opaque surface',source('SunShafts'),4,
        ToEye=g.node('CameraVectorWS'),Depth=g.node('SceneDepth'),EyeDepth=g.node('PixelDepth'),
        CameraCm=g.node('CameraPositionWS'),WorldCm=g.node('WorldPosition'),
        Pixel=g.shader('Pixel','return Parameters.SvPosition.xy;',2),Beam=beam,Ambient=ambient,
        Sun=g.vec('Sun',0.6,0,0.8,1),Haze=g.vec('Haze',0.0001,0.95,0.65,0),Gain=g.vec('Gain',1,0,0,0),**deck(g))
    g.save((g.shader('Scattered light','return Air.rgb;',Air=integral),prop.MP_EMISSIVE_COLOR),
           (g.shader('Lost direct light','return Air.a;',1,Air=integral),prop.MP_OPACITY))


def broken_sky():
    g = Graph('Sky/M_BrokenSky',shading_model=unlit,is_sky=True,two_sided=True,cast_ray_traced_shadows=False)
    sky = g.shader('Projected broken deck',source('BrokenSky'),ToEye=g.node('CameraVectorWS'),
        Field=g.texture('Field','Sky/T_Weather'),Sky=g.vec('Sky',0,0,0,0),Sun=g.vec('Sun',0.6,0,0.8,1),
        Shape=g.vec('Shape',0,0,0.7,0),CameraCm=g.node('CameraPositionWS'),
        Pixel=g.shader('Pixel','return Parameters.SvPosition.xy;',2),**deck(g))
    g.save((sky,prop.MP_EMISSIVE_COLOR))


def liquid():
    g = Graph('Sky/M_LiquidPath',shading_model=unlit, two_sided=True,disable_depth_test=True,
              blend_mode=u.BlendMode.BLEND_TRANSLUCENT,cast_ray_traced_shadows=False,
              use_translucency_vertex_fog=False)
    integral = g.shader('Liquid scattering to first opaque surface',source('LiquidPath'),4,
        ToEye=g.node('CameraVectorWS'),Depth=g.node('SceneDepth'),EyeDepth=g.node('PixelDepth'),
        CameraCm=g.node('CameraPositionWS'),WorldCm=g.node('WorldPosition'),OriginCm=g.vec('OriginCm',0,0,0,0),
        Sky=g.vec('Sky',0,0,0,0),Sun=g.vec('Sun',0.6,0,0.8,1),Medium=g.vec('Medium',193,377,0,0),
        Mist=g.vec('Mist',120,0,16,1),Drift=g.vec('Drift',0,0,0,0),Shape=g.vec('Shape',0,0,0.7,0),
        Phase=g.vec('Phase',.99,.73,.49,0),FogPhase=g.vec('FogPhase',.986,.712,.479,0),
        Transport=g.vec('Transport',0,0,0,0),Bank=g.vec('Bank',0,0,0,0),
        Wind=g.vec('Wind',1,0,0,0),Flow=g.vec('Flow',0,0,0,0),Field=g.texture('Field','Sky/T_Weather'))
    rgb = g.shader('Scattered light','return Beam.rgb;',Beam=integral)
    alpha = g.shader('Lost direct light','return Beam.a;',1,Beam=integral)
    g.save((rgb,prop.MP_EMISSIVE_COLOR),(alpha,prop.MP_OPACITY))


def airframe():
    # The sample uses the same opaque material on its metalwork and on
    # emissive range targets. Alpha selects between the two treatments.
    g = Graph('/Game/CloudLab/M_Airframe',two_sided=True)
    vertex = g.node('VertexColor')
    paint = wire(vertex,wire(vertex,g.node('AppendVector'),'A'),'B','A')
    rock = g.shader('Paint','return Pigment.rgb*(1.0-Pigment.a);',Pigment=paint)
    lamp = g.shader('Instruments and reference panels','return Pigment.rgb*Pigment.a;',Pigment=paint)
    g.save((rock,prop.MP_BASE_COLOR),(lamp,prop.MP_EMISSIVE_COLOR),
           (g.node('Constant',r=0.4),prop.MP_ROUGHNESS),
           (g.node('Constant',r=0.13),prop.MP_METALLIC),
           (g.node('Constant',r=0.16),prop.MP_SPECULAR))


def shower():
    g = Graph('Sky/M_Rain',shading_model=unlit,two_sided=True,enable_responsive_aa=True,
              cast_ray_traced_shadows=False,blend_mode=u.BlendMode.BLEND_TRANSLUCENT)
    rgb = g.node('VertexColor')
    common = dict(Seed=wire(rgb,wire(rgb,g.node('AppendVector'),'A'),'B','A'),UV=g.node('TextureCoordinate'))
    tint = g.vec('Tint',0.48,0.58,0.68,0.2)
    position = g.shader('Wrap streaks at the observer',source('RainPosition'),**common,
                        Travel=g.vec('Travel',0,0,0,0),Box=g.vec('Box',2600,2600,2600,0),
                        Drizzle=g.vec('Drizzle',0,0,-1,0.9))
    opacity = g.shader('Soft streak',source('RainOpacity'),1,**common,Tint=tint)
    g.save((position,prop.MP_WORLD_POSITION_OFFSET),(opacity,prop.MP_OPACITY),
           (g.shader('Rain light','return Tint.rgb;',Tint=tint),prop.MP_EMISSIVE_COLOR))


def terrain():
    g = Graph('/Game/CloudLab/M_Ridge')
    colour = g.shader('Speckled slopes',source('Ridge'),WorldCm=g.node('WorldPosition'),
                      Up=g.node('PixelNormalWS'),Field=g.texture('Field','Sky/T_Weather'))
    tint = g.vec('Climate',0.24,0.32,0.44,0.048)
    coverage = g.shader('Aerial attenuation',"""
float km = length(WorldCm-EyeCm)*1e-5;
return exp(-Power.w*km);
""",1,WorldCm=g.node('WorldPosition'),EyeCm=g.node('CameraPositionWS'),
        Power=tint)
    light = g.shader('Skylight fill and distance haze',"""
return (1-Visible)*Climate.rgb+0.43*Visible*(Rock+0.036)*Climate.rgb;
""",Visible=coverage,Rock=colour,Climate=tint)
    base = g.shader('Reduce distant contrast','return Rock * Visible;',Rock=colour,Visible=coverage)
    g.save((base,prop.MP_BASE_COLOR),(g.node('Constant',r=0.81),prop.MP_ROUGHNESS),
           (light,prop.MP_EMISSIVE_COLOR))


builders = dict(volume=volume, beer=lambda: volume(True), stars=lambda: skydome(False),
                projection=lambda: skydome(True), earth=earth, meter=meter, liquid=liquid,
                rain=shower, terrain=terrain, airframe=airframe,
                broken=broken_volume, brokenbeer=lambda: broken_volume(True), brokensky=broken_sky,
                beams=lambda: beams(False), window=lambda: beams(True),
                shafts=lambda: shafts(True), skyshafts=lambda: shafts(False))
selection = os.environ.get("OPENCLOUDS_MATERIALS", "all")
for key in (builders if selection == "all" else selection.split(",")):
    builders[key]()
