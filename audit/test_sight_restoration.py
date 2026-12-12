import pathlib
import runpy
import struct
import unittest

ROOT=pathlib.Path(__file__).resolve().parent.parent
M=runpy.run_path(str(ROOT/'native-builder/sight_restoration.py'))

def texture(w=128,h=128,fmt=b'DXT1',mips=None):
    levels=max(w,h).bit_length() if mips is None else mips
    block=8 if fmt==b'DXT1' else 16
    size=lambda a,b:((a+3)//4)*((b+3)//4)*block
    header=[0]*32
    header[0]=int.from_bytes(b'DDS ','little')
    header[1]=124;header[2]=659463
    header[3]=h;header[4]=w;header[5]=size(w,h);header[7]=levels
    header[19]=32;header[20]=4;header[21]=int.from_bytes(fmt,'little')
    header[27]=4198408
    wrapper=b'TBX\0'+struct.pack('<II',0x70,36)+bytes(24)
    return wrapper+struct.pack('<32I',*header)+bytes(sum(size(max(1,w>>i),max(1,h>>i)) for i in range(levels)))

class SightRestorationTests(unittest.TestCase):
    def test_observed_layout_sizes(self):
        for w,fmt,expected in [(128,b'DXT1',11100),(128,b'DXT5',22036),(256,b'DXT5',87572)]:
            raw=texture(w,w,fmt)
            self.assertEqual(len(raw),expected)
            self.assertEqual(M['texture_info'](raw),{'width':w,'height':w,'mips':w.bit_length(),'format':fmt.decode()})
        for raw in (texture()[:-1],texture()+b'x',texture(mips=7),texture(fmt=b'DXT3')):
            with self.assertRaises(ValueError):
                M['texture_info'](raw)

    def test_full_coverage_and_format_policy(self):
        stock={k:texture() for k in M['KEYS']}
        repl={k:texture(fmt=b'DXT5') if k in M['FORMAT_TRANSITIONS'] else v for k,v in stock.items()}
        rows=M['compare'](stock,repl)
        self.assertEqual(len(rows),5)
        self.assertEqual(sum(r['changed'] for r in rows),3)
        bad=dict(repl);key=next(iter(M['KEYS']-M['FORMAT_TRANSITIONS']))
        bad[key]=texture(fmt=b'DXT5')
        with self.assertRaises(ValueError):
            M['compare'](stock,bad)
        bad=dict(repl);bad[key]=texture(256,256)
        with self.assertRaises(ValueError):
            M['compare'](stock,bad)
        del bad[key]
        with self.assertRaises(ValueError):
            M['compare'](stock,bad)
        with self.assertRaisesRegex(ValueError,'overlaps'):
            M['prepare']('missing','missing',{key:'weapons'})

    def test_pinned_paths(self):
        key=runpy.run_path(str(ROOT/'audit/feu_menu_sources.py'))['name_key']
        self.assertEqual({key('graphics/_common/_textures/weapons/_shared/'+n) for n in M['TARGETS']},M['KEYS'])

if __name__=='__main__':
    unittest.main()
