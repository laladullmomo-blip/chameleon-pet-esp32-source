"""Independent format/oracle checks for the new indexed scene resources."""
from pathlib import Path
import hashlib
from bisect import bisect_right
from fractions import Fraction
import importlib.util
import json
import subprocess
import tempfile
import unittest
from PIL import Image

ROOT=Path(__file__).resolve().parent.parent
spec=importlib.util.spec_from_file_location("scene_assets",ROOT/"scripts/build_scene_backgrounds.py")
assets=importlib.util.module_from_spec(spec);spec.loader.exec_module(assets)

def native_source_cells():
    # Locate destination pixel centres between exact source-cell boundaries.
    # Pillow's floating-point NEAREST lands just below the boundary at pixel
    # 116 (31 instead of 32); rational intervals define the portable contract.
    edges=[Fraction(cell*466,128) for cell in range(129)]
    return [bisect_right(edges,Fraction(2*pixel+1,2))-1 for pixel in range(466)]

def colors565(image):
    rgb=image.convert("RGB").tobytes()
    return [((rgb[i]>>3)<<11)|((rgb[i+1]>>2)<<5)|(rgb[i+2]>>3) for i in range(0,len(rgb),3)]

class IndexedSceneTests(unittest.TestCase):
    def test_native_sampling_has_exact_cell_boundaries(self):
        cells=native_source_cells()
        self.assertEqual(cells[:16],[0,0,0,0,1,1,1,2,2,2,2,3,3,3,3,4])
        self.assertEqual((cells[116],cells[232],cells[233],cells[349],cells[-1]),(32,63,64,96,127))
        self.assertTrue(all(0<=cell<128 for cell in cells))

    def test_flat_color_is_one_entry(self):
        palette,data=assets.indexed(Image.new("RGB",(128,128),(255,0,0)))
        self.assertEqual(palette,[0xf800]);self.assertEqual(data,bytes(128*128))

    def test_true_pixel_grid_and_palette_endianness(self):
        image=Image.new("RGB",(128,128))
        image.putdata([(255,0,0) if x<64 else (0,255,0) if y<64 else (0,0,255) for y in range(128) for x in range(128)])
        palette,data=assets.indexed(image)
        self.assertEqual([palette[i] for i in data],colors565(image))
        self.assertEqual(set(palette),{0xf800,0x07e0,0x001f})
        self.assertEqual(palette[0].to_bytes(2,"little"),b"\x00\xf8")

    def test_larger_pixel_art_samples_nearest_without_blur(self):
        image=Image.new("RGB",(128,128))
        image.putdata([((255,0,0),(0,255,0),(0,0,255))[(x+y)%3] for y in range(128) for x in range(128)])
        larger=image.resize((1024,1024),Image.Resampling.NEAREST)
        palette,data=assets.indexed(larger)
        self.assertEqual([palette[i] for i in data],colors565(image))

    def test_more_than_256_colors_is_bounded_and_deterministic(self):
        image=Image.new("RGB",(128,128));image.putdata([(x*2,y*2,(x*7+y*3)%256) for y in range(128) for x in range(128)])
        first=assets.indexed(image);self.assertEqual(first,assets.indexed(image))
        self.assertLessEqual(len(first[0]),256);self.assertLess(max(first[1]),len(first[0]))
        self.assertLessEqual(len(first[1])+2*len(first[0]),16896)

    def test_transparent_or_rectangular_art_is_rejected(self):
        with self.assertRaises(ValueError):assets.indexed(Image.new("RGBA",(128,128),(1,2,3,0)))
        with self.assertRaises(ValueError):assets.indexed(Image.new("RGB",(128,64)))

    def test_real_sources_and_committed_manifest(self):
        paths=[ROOT/"main/assets/scenes"/(name+".png") for name in assets.SCENES]
        if not all(path.exists() for path in paths):self.skipTest("new scene artwork is not generated yet")
        source,audit=assets.build()
        self.assertEqual(source,(ROOT/"main/chameleon_scene_data.c").read_text())
        self.assertEqual(audit,json.loads((ROOT/"main/assets/scenes/packed-manifest.json").read_text()))
        self.assertEqual(audit["c_source_sha256"],hashlib.sha256(source.encode()).hexdigest())
        self.assertEqual(len(audit["scenes"]),6);self.assertLessEqual(audit["flash_pixel_bytes"],101376)
        for entry,path in zip(audit["scenes"],paths):
            with Image.open(path) as image:palette,data=assets.indexed(image)
            raw=b"".join(color.to_bytes(2,"little") for color in palette)
            self.assertEqual(hashlib.sha256(raw).hexdigest(),entry["palette_sha256"])
            self.assertEqual(hashlib.sha256(data).hexdigest(),entry["indices_sha256"])
            self.assertNotIn("/Users/",json.dumps(entry))

    def test_real_cpp_cache_matches_independent_pillow_render(self):
        paths=[ROOT/"main/assets/scenes"/(name+".png") for name in assets.SCENES]
        if not all(path.exists() for path in paths):self.skipTest("new scene artwork is not generated yet")
        with tempfile.TemporaryDirectory(prefix="ch-scene-pixels-") as temp:
            folder=Path(temp);expected=[]
            for path in paths:
                # This oracle does not use indexed() or the decoder's integer
                # coordinate formula. Pillow independently samples/quantizes
                # the PNG; exact rational cell intervals expand that grid.
                with Image.open(path) as image:
                    native=image.convert("RGB").resize((128,128),Image.Resampling.NEAREST)
                    native=native.quantize(colors=256,method=Image.Quantize.MEDIANCUT,dither=Image.Dither.NONE).convert("RGB")
                grid=colors565(native);cells=native_source_cells()
                raw=b"".join(grid[sy*128+sx].to_bytes(2,"little") for sy in cells for sx in cells)
                oracle=folder/(path.stem+".rgb565");oracle.write_bytes(raw);expected.append(str(oracle))
            data=folder/"data.o";binary=folder/"scene-pixel-checks"
            subprocess.run(["cc","-std=c11","-O1","-I"+str(ROOT/"main"),"-c",str(ROOT/"main/chameleon_scene_data.c"),"-o",str(data)],check=True)
            subprocess.run(["c++","-std=c++17","-O1","-Wall","-Wextra","-Werror","-DLV_CONF_INCLUDE_SIMPLE",
                "-I"+str(ROOT/"tests/chameleon_ui"),"-I"+str(ROOT/"managed_components/lvgl__lvgl"),"-I"+str(ROOT/"main"),
                str(ROOT/"main/chameleon_scene_background.cpp"),str(ROOT/"tests/chameleon_scene_background_resource_test.cpp"),str(data),"-o",str(binary)],check=True)
            subprocess.run([str(binary),*expected],check=True)

if __name__=="__main__":unittest.main()
