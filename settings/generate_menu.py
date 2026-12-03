import json,pathlib
root=pathlib.Path(__file__).resolve().parent.parent
schema=json.loads((root/'settings/schema.json').read_text())
lines=['-- Optional FC4Hook Lua 5.4 menu; no engine writes, no network.', '-- Requires separately trusted FC4Hook. Not the original options screen.', 'local specs = {']
for k,s in schema.items():
    v='{' + ','.join(json.dumps(v) for v in s['values']) + '}' if s['type']=='enum' else 'nil'
    d=json.dumps(s['default']); lines.append('  {key='+json.dumps(k)+', label='+json.dumps(s['label'])+', group='+json.dumps(s['group'])+', default='+d+', values='+v+', min='+str(s.get('min',0))+', max='+str(s.get('max',0))+'},')
lines+=['}']
lines.append('''local path = "Enhanced.cfg"
local state = {}
local bykey = {}
for _,s in ipairs(specs) do state[s.key]=s.default; bykey[s.key]=s end
local function valid(s,v)
  if s.values then for _,x in ipairs(s.values) do if v==x then return true end end; return false end
  return type(v)=="number" and v==math.floor(v) and v>=s.min and v<=s.max
end
local ok, raw=pcall(fc4.read_file,path)
if ok and type(raw)=="string" and #raw<=16384 then
  local seen, candidate, good={}, {}, true
  for line in raw:gmatch("[^\\r\\n]+") do
    if not line:match("^%s*$") and not line:match("^%s*#") then
      local k,v=line:match("^%s*([%w_]+)%s*=%s*(.-)%s*$")
      local s=bykey[k or ""]
      if not s or seen[k] then good=false; break end
      if not s.values then v=tonumber(v) end
      if not valid(s,v) then good=false; break end
      candidate[k]=v; seen[k]=true
    end
  end
  if good then for k,v in pairs(candidate) do state[k]=v end end
end
local w=fc4.ui.window("Enhanced - Parametres graphiques", {width=600,height=680})
w:text("Configuration uniquement - HDR/DLSS/Reflex inactifs. FPS au lancement diagnostic avec --settings. Aucun changement a chaud.")
local status=w:text("Enregistrer puis reconstruire hors jeu pour les modules.")
local group=""
for _,spec in ipairs(specs) do
  local s=spec
  if group~=s.group then group=s.group; w:separator(group) end
  if s.values then
    local idx=1; for i,v in ipairs(s.values) do if v==state[s.key] then idx=i end end
    w:combo(s.label,s.values,idx,function(i) if s.values[i] then state[s.key]=s.values[i] end end)
  else
    w:slider(s.label,s.min,s.max,state[s.key],function(v) state[s.key]=math.floor(v+0.5) end)
  end
end
w:button("Enregistrer la configuration",function()
  if state.hdr~="off" and state.natural=="on" then status:set("Desactiver FC4 Natural SDR avant HDR."); return end
  if state.upscaler~="native" and state.natural=="on" then status:set("Desactiver FC4 Natural avant DLSS/DLAA."); return end
  if state.upscaler~="native" and (state.alpha_to_coverage=="1" or state.alpha_to_coverage=="2") then status:set("Conserver Alpha to Coverage ou choisir 0 avant DLSS/DLAA."); return end
  if state.reflex~="off" and state.gpu_buffered_frames~="preserve" then status:set("Conserver la file GPU avant Reflex."); return end
  local rows={}
  for _,s in ipairs(specs) do if not valid(s,state[s.key]) then status:set("Valeur incorrecte: "..s.key);return end; rows[#rows+1]=s.key.."="..tostring(state[s.key]) end
  local ok,result=pcall(fc4.write_file,path,table.concat(rows,"\\n").."\\n")
  if not ok or result==false then status:set("Echec ecriture");return end
  local readok,check=pcall(fc4.read_file,path)
  if readok and check==table.concat(rows,"\\n").."\\n" then status:set("Configuration enregistree. Aucun effet applique.") else status:set("Ecriture non verifiee.") end
end)
''')
(root/'menu/Enhanced.lua').write_text('\n'.join(lines),encoding='utf-8')
