"""Static, exact-build TXAA mode map; no game code execution or shader redistribution."""
import argparse, hashlib, json, pathlib, re, struct
import importlib.util
spec=importlib.util.spec_from_file_location('fc4_shader_inspector', pathlib.Path(__file__).with_name('fc4_shader_inspect.py'))
mod=importlib.util.module_from_spec(spec); spec.loader.exec_module(mod)
EXPECTED='6294d6526860737890b1688eeadb428af0660e256ea76978f0e26a6bed2b83ee'

def analyze(data):
    digest=hashlib.sha256(data).hexdigest()
    if digest!=EXPECTED: raise ValueError('Unsupported TXAA build: SHA-256 mismatch')
    shaders={int(s['file_offset'],16):s for s in mod.inspect(data)}
    # Exact-build .text/raw and .rdata/raw mappings from PE section table.
    # lea rsi,[rdi+disp8]; lea rdx,[rip+rel32]; xor r9d,r9d; mov r8d,size;
    # mov rcx,rbx; mov [rsp+20h],rsi; call [rax+78h] (CreatePixelShader).
    pat=re.compile(rb'\x48\x8d\x77(.)\x48\x8d\x15(.{4})\x45\x33\xc9\x41\xb8(.{4})\x48\x8b\xcb\x48\x89\x74\x24\x20\xff\x50\x78',re.S)
    entries={}
    for m in pat.finditer(data,0x400,0xbea4):
        off=m[1][0]; mode=off//8-1
        if off%8 or not 0<=mode<12: continue
        lea_next_rva=m.start()+11-0x400+0x1000
        target=lea_next_rva+struct.unpack('<i',m[2])[0]-0xd000+0xc000
        shader=shaders.get(target)
        if not shader or shader['size']!=struct.unpack('<I',m[3])[0] or shader['stage']!='pixel' or mode in entries: raise ValueError('Shader table inconsistency')
        entries[mode]={'mode':mode,'create_rva':hex(m.start()-0x400+0x1000), 'dxbc':shader}
    if sorted(entries)!=list(range(12)): raise ValueError('Incomplete mode map')
    # GLSL siblings in the same DLL; matching order and resource signatures provide
    # supporting evidence, not proof of DX bytecode semantics or active engine mode.
    gl=[]
    for m in re.finditer(rb'layout\(std140\) uniform;',data):
        s=data[m.start():].split(b'\0',1)[0]
        if len(s)>10000: raise ValueError('Unexpected GLSL length')
        gl.append((m.start(),s))
    if len(gl)!=13 or b'gl_Position' not in gl[0][1]: raise ValueError('Unexpected GLSL inventory')
    for i,(offset,s) in enumerate(gl[1:]):
        e=entries[i]; msaa=len(set(re.findall(rb'texelFetch\(tex0, iPos, ([0-9]+)\)',s)))
        depth=b'xyd.z = textureLod(tex1' in s
        motion=b'vec2 mv = textureLod(tex1' in s
        history=b'textureLod(tex2, mvPos' in s
        diagnostic=b'abs(maxOut - outReprojected.a)' in s
        role='depth' if depth else 'motion' if motion else 'unused'
        resources={b['slot']:b for b in e['dxbc']['bindings'] if b['type']==2}
        expected_slots=({0} if msaa else set())|({1} if depth or motion else set())|({2} if history else set())
        if set(resources)!=expected_slots or (msaa and resources[0]['samples']!=msaa): raise ValueError('GLSL/DXBC binding mismatch')
        e.update(glsl_offset=hex(offset),glsl_sha256=hashlib.sha256(s).hexdigest(),msaa=msaa,slot1_candidate=role,slot2_reprojected_candidate=history,glsl_difference_visualization=diagnostic,glsl_motion_y_negated=b'mv.y = -mv.y' in s,glsl_motion_added_to_uv=b'mvPos = txaaPV.pos.zw + mv' in s)
    return {'source_sha256':digest,'mode_selection_rva':'0x393d','mode_argument':7,'dxbc_table_count':len(entries),'shader_variants':[entries[i] for i in range(12)],'runtime_mode_known':False,'dlss_activation_allowed':False,'note':'GLSL role inference corroborated by DXBC resource bindings; actual D3D11 shader math and game-selected mode not verified. Diagnostic difference shaders are not proven final scene color.'}

if __name__=='__main__':
    p=argparse.ArgumentParser(); p.add_argument('dll',type=pathlib.Path); a=p.parse_args()
    print(json.dumps(analyze(a.dll.read_bytes()),indent=2))
