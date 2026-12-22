"""Catch a changed HLSL block shipped with a stale Unreal material."""
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "Tools"))
from cloud_shader import source


class MaterialTests(unittest.TestCase):
    def test_material_expressions_include_current_shaders(self):
        plugin = ROOT / "Plugins/OpenClouds/Content"
        game = ROOT / "Content/CloudLab"
        expressions = {
            plugin / "Native/M_BrokenBeer": ("BrokenVolume", "BrokenBand", "Diffuse", "CloudAlbedo", "Repeated"),
            plugin / "Native/M_BrokenVolume": ("BrokenVolume", "BrokenBand", "Diffuse", "CloudAlbedo", "Repeated"),
            plugin / "Native/M_SunBeams": ("SunBeams",),
            plugin / "Native/M_SunShafts": ("SunShafts",),
            plugin / "Sky/M_BrokenSky": ("BrokenSky",),
            plugin / "Sky/M_SunShafts": ("SunShafts",),
            plugin / "Sky/M_SunWindow": ("SunWindow",),
            plugin / "Native/M_CloudBeer": ("Volume", "Conservative", "Diffuse", "CloudAlbedo", "Repeated"),
            plugin / "Native/M_CloudVolume": ("Volume", "Conservative", "Diffuse", "CloudAlbedo", "Repeated"),
            plugin / "Native/M_EarthSky": ("Stars",),
            plugin / "Native/M_Starfield": ("Celestial",),
            plugin / "Sky/M_LiquidPath": ("LiquidPath",),
            plugin / "Sky/M_Rain": ("RainPosition", "RainOpacity"),
            plugin / "Sky/M_SkyProjection": ("Portable",),
            game / "M_Ridge": ("Ridge",),
        }

        # UE 5.9 stores these ASCII custom expressions in the source asset.
        # Ignore blank lines at include boundaries and platform line endings.
        def normalized(raw):
            return b"\n".join(line for line in raw.replace(b"\r\n", b"\n").split(b"\n") if line.strip())

        for material, names in expressions.items():
            data = normalized(material.with_suffix(".uasset").read_bytes())
            for name in names:
                with self.subTest(material=material.name, block=name):
                    body = normalized(source(name).encode("ascii"))
                    self.assertTrue(body and body in data, "Rebuild the material with Tools/build_materials.py")
