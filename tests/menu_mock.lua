local data="upscaler=quality_m\npeak_nits=1200\n"
local callbacks={}; local status=""; local initial={}
local w={}
function w:text(t) return {set=function(_,v) status=v end} end
function w:separator() end
function w:combo(label,opts,i,fn) initial[label]=opts[i]; callbacks[label]=fn end
function w:slider(label,lo,hi,value,fn) initial[label]=value; callbacks[label]=fn end
function w:button(label,fn) callbacks[label]=fn end
fc4={ui={window=function()return w end},read_file=function(p) assert(p=="Enhanced.cfg"); return data end,write_file=function(p,v) assert(p=="Enhanced.cfg");data=v;return true end}
dofile("menu/Enhanced.lua")
assert(initial["DLSS (projet)"]=="quality_m");assert(initial["Pic lumineux (nits)"]==1200)
callbacks["HDR natif (projet)"](2);callbacks["FC4 Natural SDR"](2);callbacks["Enregistrer la configuration"]();assert(status:find("Desactiver"));assert(data=="upscaler=quality_m\npeak_nits=1200\n")
callbacks["FC4 Natural SDR"](1);callbacks["Enregistrer la configuration"]();assert(data:find("hdr=scrgb"));assert(status:find("Aucun effet applique"))
local saved=data
callbacks["HDR natif (projet)"](1);callbacks["FC4 Natural SDR"](2);callbacks["Enregistrer la configuration"]();assert(status:find("DLSS/DLAA"));assert(data==saved)
callbacks["FC4 Natural SDR"](1);callbacks["Alpha to Coverage (0/1/2)"](3);callbacks["Enregistrer la configuration"]();assert(status:find("Alpha to Coverage"));assert(data==saved)
callbacks["Alpha to Coverage (0/1/2)"](1);callbacks["NVIDIA Reflex (projet, inactif)"](2);callbacks["File rendu GPU (0-3, essai)"](3);callbacks["Enregistrer la configuration"]();assert(status:find("file GPU"));assert(data==saved)
print("Lua 5.4 menu mock PASS")
