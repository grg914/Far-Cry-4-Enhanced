"""Generate only signatures and binding metadata; no shader bytecode."""
import json, pathlib, re
ROOT=pathlib.Path(__file__).resolve().parents[1]
def generate(evidence):
    rows={}
    for shader in evidence['candidates']:
        if 'temporal_scene' not in shader['labels'] or shader['stage']!='pixel':continue
        h=shader['sha256']
        if not re.fullmatch('[0-9a-f]{64}',h):raise ValueError('invalid digest')
        def slot(names,typ,limit):
            bindings=[b for b in shader['bindings'] if b['name'] in names and b['type']==typ]
            if not bindings:return -1
            if len(bindings)!=1 or bindings[0]['count']!=1 or not 0<=bindings[0]['slot']<limit:raise ValueError('ambiguous binding')
            return bindings[0]['slot']
        row=(slot({'MotionVectorsTexture','MotionVectorsTexture_TextureObject'},2,128),slot({'MotionVectorsHistoryTexture'},2,128),slot({'SceneColorTexture'},2,128),slot({'SceneColorPreviousFrameTexture'},2,128),slot({'SceneColorAccumulationTexture'},2,128),slot({'CTemporalEffectsProvider'},0,14))
        if min(row[:4])<0 or len(set(row[:4]))!=4 or (row[4]>=0 and row[4] in row[:4]):raise ValueError('missing or overlapping SRV')
        if h in rows and rows[h]!=row:raise ValueError('conflicting digest')
        rows[h]=row
    if not rows:raise ValueError('empty registry')
    return '// Generated from local shader reflection; no shader bytecode.\n'+''.join('    {"'+h+'", {'+', '.join(map(str,r))+'}},\n' for h,r in sorted(rows.items()))
if __name__=='__main__':
    (ROOT/'src/temporal_registry.inc').write_text(generate(json.loads((ROOT/'audit/native-pipeline-evidence.json').read_text())),encoding='utf-8')
