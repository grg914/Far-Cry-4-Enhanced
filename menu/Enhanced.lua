-- Optional FC4Hook Lua 5.4 menu; no engine writes, no network.
-- Requires separately trusted FC4Hook. Not the original options screen.
local specs = {
  {key="fps_overlay", label="Compteur FPS (on=temps image; fps_latency=projet)", group="Affichage (redemarrage)", default="off", values={"off","on","fps","fps_latency"}, min=0, max=0},
  {key="upscaler", label="DLSS (projet)", group="Reconstruction", default="native", values={"native","quality_k","quality_m","balanced_k","performance_m","dlaa_k","dlaa_m"}, min=0, max=0},
  {key="reflex", label="NVIDIA Reflex (projet, inactif)", group="Latence", default="off", values={"off","on","on_boost"}, min=0, max=0},
  {key="hdr", label="HDR natif (projet)", group="HDR", default="off", values={"off","scrgb"}, min=0, max=0},
  {key="peak_nits", label="Pic lumineux (nits)", group="HDR", default=1000, values=nil, min=400, max=2000},
  {key="paper_white", label="Blanc diffus (nits)", group="HDR", default=203, values=nil, min=100, max=300},
  {key="ui_white", label="Blanc interface (nits)", group="HDR", default=180, values=nil, min=80, max=300},
  {key="quality_preset", label="Qualite scene - Ultra", group="Moteur", default="preserve", values={"preserve","ultra"}, min=0, max=0},
  {key="lighting_quality", label="Eclairage - Ultra High", group="Moteur", default="preserve", values={"preserve","ultrahigh"}, min=0, max=0},
  {key="alpha_to_coverage", label="Alpha to Coverage (0/1/2)", group="Moteur", default="preserve", values={"preserve","0","1","2"}, min=0, max=0},
  {key="texture", label="Textures", group="Moteur", default="preserve", values={"preserve","ultrahigh"}, min=0, max=0},
  {key="mip0", label="Mip0 (full=detail, reduced=fluidite a tester)", group="Moteur", default="preserve", values={"preserve","full","reduced"}, min=0, max=0},
  {key="geometry_quality", label="Geometrie", group="Moteur - qualite individuelle", default="preserve", values={"preserve","high","veryhigh","ultrahigh"}, min=0, max=0},
  {key="terrain_quality", label="Terrain", group="Moteur - qualite individuelle", default="preserve", values={"preserve","high","veryhigh","ultrahigh"}, min=0, max=0},
  {key="vegetation_quality", label="Vegetation", group="Moteur - qualite individuelle", default="preserve", values={"preserve","high","veryhigh","ultrahigh"}, min=0, max=0},
  {key="water_quality", label="Eau", group="Moteur - qualite individuelle", default="preserve", values={"preserve","high","veryhigh","ultrahigh"}, min=0, max=0},
  {key="environment_quality", label="Environnement", group="Moteur - qualite individuelle", default="preserve", values={"preserve","high","veryhigh","ultrahigh"}, min=0, max=0},
  {key="postfx_quality", label="Post FX", group="Moteur - qualite individuelle", default="preserve", values={"preserve","high","veryhigh","ultrahigh"}, min=0, max=0},
  {key="gpu_buffered_frames", label="File rendu GPU (0-3, essai)", group="Performance (redemarrage)", default="preserve", values={"preserve","0","1","2","3"}, min=0, max=0},
  {key="motion_blur", label="Flou de mouvement", group="Performance (redemarrage)", default="preserve", values={"preserve","off","on"}, min=0, max=0},
  {key="tree_tessellation", label="Tessellation des arbres", group="Performance (redemarrage)", default="preserve", values={"preserve","off","on"}, min=0, max=0},
  {key="fov_mode", label="Champ de vision - mode", group="Camera (redemarrage)", default="preserve", values={"preserve","custom"}, min=0, max=0},
  {key="fov_scale_pct", label="Champ de vision - facteur (%)", group="Camera (redemarrage)", default=130, values=nil, min=100, max=175},
  {key="viewmodel_fov", label="Champ de vision arme (degres)", group="Camera (redemarrage)", default="preserve", values={"preserve","75","80","85","90","95","100","105","110","115","120"}, min=0, max=0},
  {key="action_fov", label="FOV actions et conduite (projet)", group="Camera (redemarrage)", default="preserve", values={"preserve","requested"}, min=0, max=0},
  {key="natural", label="FC4 Natural SDR", group="Post-traitement", default="off", values={"off","on"}, min=0, max=0},
  {key="sharpness_pct", label="Nettete (%)", group="Post-traitement", default=12, values=nil, min=0, max=50},
  {key="saturation_pct", label="Saturation (%)", group="Post-traitement", default=96, values=nil, min=50, max=150},
  {key="improved_graphics", label="Improved Graphics", group="Modules (redemarrage)", default="off", values={"off","on"}, min=0, max=0},
  {key="weapons", label="Weapons and Attachments", group="Modules (redemarrage)", default="off", values={"off","on"}, min=0, max=0},
  {key="blood", label="Blood Size Splatter x3", group="Modules (redemarrage)", default="off", values={"off","on"}, min=0, max=0},
  {key="e3_lighting", label="Golden Path - E3 Lighting", group="Modules (redemarrage)", default="off", values={"off","on"}, min=0, max=0},
  {key="vibrant_water", label="Golden Path - Vibrant Water", group="Modules (redemarrage)", default="off", values={"off","on"}, min=0, max=0},
  {key="dof_remover", label="Golden Path - DOF Remover (module)", group="Modules (redemarrage)", default="off", values={"off","on"}, min=0, max=0},
  {key="ads_mode", label="Sensibilite ADS (projet, inactive)", group="Commandes", default="preserve", values={"preserve","custom"}, min=0, max=0},
  {key="ads_scale_pct", label="Multiplicateur visee ADS (%)", group="Commandes", default=100, values=nil, min=25, max=200},
}
local path = "Enhanced.cfg"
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
  for line in raw:gmatch("[^\r\n]+") do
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
  local ok,result=pcall(fc4.write_file,path,table.concat(rows,"\n").."\n")
  if not ok or result==false then status:set("Echec ecriture");return end
  local readok,check=pcall(fc4.read_file,path)
  if readok and check==table.concat(rows,"\n").."\n" then status:set("Configuration enregistree. Aucun effet applique.") else status:set("Ecriture non verifiee.") end
end)
