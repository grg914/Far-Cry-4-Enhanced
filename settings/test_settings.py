import unittest,tempfile,pathlib,xml.etree.ElementTree as ET,subprocess,sys
from stage import parse,defaults,settings_text,plan,stage,ROOT
class Tests(unittest.TestCase):
 def test_direct_backend_validation(self):
  from stage import transform_profile
  from apply_profile import prepare
  raw=b'<GamerProfile><RenderProfile FOVScaleFactor="1.5"><CustomQuality><quality/></CustomQuality></RenderProfile></GamerProfile>'
  missing=defaults();del missing['fov_mode']
  for bad in (missing,{**defaults(),'unknown':1},{**defaults(),'fov_mode':'custom','fov_scale_pct':999},{**defaults(),'peak_nits':True},{**defaults(),'fov_scale_pct':130.0},{**defaults(),'upscaler':'invalid'},{**defaults(),'hdr':'scrgb','natural':'on'}):
   with self.subTest(bad=bad):
    for call in (lambda:plan(bad),lambda:transform_profile(bad,raw),lambda:prepare(bad,raw)):
     with self.assertRaises(ValueError):call()
  self.assertEqual(transform_profile(defaults(),raw)[0],raw)
 def test_defaults(self):self.assertEqual(parse(settings_text(defaults())),defaults())
 def test_bad(self):
  for s in ('bad=1','hdr=off\nhdr=scrgb','peak_nits=2001','hdr=scrgb\nnatural=on','upscaler=performance','peak_nits=nan'):
   with self.subTest(s=s),self.assertRaises(ValueError):parse(s)
 def test_stage(self):
  with tempfile.TemporaryDirectory() as t:
   p=pathlib.Path(t);f=p/'original.xml';raw=b'<GamerProfile><RenderProfile ResolutionX="3840" DisableLoadingMip0="1"><CustomQuality><quality TextureQuality="low" WaterQuality="ultrahigh"/></CustomQuality></RenderProfile><SoundProfile Language="french"/></GamerProfile>';f.write_bytes(raw)
   o=stage(parse('texture=ultrahigh\nmip0=full\nnatural=on\nsharpness_pct=20'),f,p/'out');self.assertEqual(f.read_bytes(),raw);r=ET.parse(o/'GamerProfile.xml').getroot();self.assertEqual(r.find('RenderProfile').get('DisableLoadingMip0'),'0');self.assertEqual(r.find('RenderProfile/CustomQuality/quality').get('WaterQuality'),'ultrahigh');self.assertEqual(r.find('SoundProfile').get('Language'),'french');self.assertIn('Strength=0.2',(o/'reshade/Enhanced-SDR.ini').read_text());self.assertRaises(FileExistsError,stage,defaults(),f,o)
 def test_plan(self):
  p=plan(parse('hdr=scrgb\nupscaler=quality_m\ne3_lighting=on\nblood=on'));self.assertEqual(p['runtime_effective'],{'upscaler':'native','hdr':'off','reflex':'off','fps_overlay':'off'});self.assertEqual(p['golden_packages'],['E3 2014 Lighting.a3']);self.assertEqual(p['native_builder_flags'],['--blood'])
 def test_dof_module_staging_only(self):
  from apply_profile import prepare
  from stage import transform_profile
  raw=b'<GamerProfile><RenderProfile><CustomQuality><quality/></CustomQuality></RenderProfile></GamerProfile>'
  self.assertEqual(defaults()['dof_remover'],'off')
  self.assertNotIn('DOF Remover FC4.a3',plan(defaults())['golden_packages'])
  s=parse('dof_remover=on\nvibrant_water=on')
  self.assertEqual(plan(s)['golden_packages'],['vibrantwater.a3','DOF Remover FC4.a3'])
  self.assertEqual(transform_profile(s,raw)[0],raw)
  with self.assertRaisesRegex(ValueError,'dof_remover'):prepare(parse('dof_remover=on'),raw)
  with self.assertRaises(ValueError):parse('dof_remover=custom')
 def test_dof_profile_merge_plan(self):
  from apply_profile import prepare
  raw=b'<GamerProfile><RenderProfile><CustomQuality><quality/></CustomQuality></RenderProfile></GamerProfile>'
  self.assertTrue(plan(parse('dof_remover=on'))['dof_profile_merge']['requested'])
  self.assertEqual(plan(parse('dof_remover=on'))['dof_profile_merge']['source'],'stock_patch')
  self.assertFalse(plan(parse('improved_graphics=on'))['dof_profile_merge']['requested'])
  s=parse('dof_remover=on\nimproved_graphics=on')
  self.assertTrue(plan(s)['dof_profile_merge']['requested'])
  self.assertEqual(plan(s)['dof_profile_merge']['source'],'graphics')
  self.assertFalse(plan(s)['dof_profile_merge']['game_effect_verified'])
  with self.assertRaisesRegex(ValueError,'dof_remover'):prepare(s,raw)
 def test_overlay_reflex(self):
  p=plan(parse('fps_overlay=on\nreflex=on_boost'))
  self.assertEqual(p['diagnostic_launch_args'],['--fps'])
  self.assertEqual(p['runtime_effective']['fps_overlay'],'off')
  self.assertEqual(p['runtime_effective']['reflex'],'off')
  self.assertIn('reflex',p['pending_engine_binding'])
  self.assertEqual(plan(defaults())['diagnostic_launch_args'],[])
  self.assertEqual(plan(parse('fps_overlay=fps'))['diagnostic_launch_args'],['--fps-only'])
  p=plan(parse('fps_overlay=fps_latency'));self.assertEqual(p['diagnostic_launch_args'],['--fps-only']);self.assertTrue(p['fps_latency_pending'])
  for value in ('fps_overlay=yes','reflex=boost'):
   with self.subTest(value=value),self.assertRaises(ValueError):parse(value)
 def test_dlss_modes(self):
  for mode in ('quality_k','quality_m','balanced_k','performance_m','dlaa_k','dlaa_m'):
   with self.subTest(mode=mode):
    p=plan(parse('upscaler='+mode))
    self.assertEqual(p['requested']['upscaler'],mode)
    self.assertEqual(p['runtime_effective']['upscaler'],'native')
    self.assertIn('upscaler',p['pending_engine_binding'])
    self.assertFalse(p['setting_availability']['upscaler']['activation_allowed'])
    if mode in ('dlaa_k','dlaa_m'):
     self.assertNotIn('resolution_geometry',p['setting_availability']['upscaler']['requires'])
 def test_temporal_compatibility_policy(self):
  from stage import transform_profile
  raw=b'<GamerProfile><RenderProfile AntiAliasingMode="5" EnableSubResolution="0"><CustomQuality><quality/></CustomQuality></RenderProfile></GamerProfile>'
  for mode in ('quality_k','quality_m','balanced_k','performance_m','dlaa_k','dlaa_m'):
   for extra in ('natural=on','alpha_to_coverage=1','alpha_to_coverage=2'):
    with self.subTest(mode=mode,extra=extra),self.assertRaises(ValueError):parse('upscaler='+mode+'\n'+extra)
   new,report=transform_profile(parse('upscaler='+mode+'\nmip0=preserve'),raw)
   self.assertEqual(new,raw)
   policy=report['reconstruction_policy']
   self.assertEqual(policy['effective'],'native')
   self.assertFalse(policy['activation_allowed'])
   self.assertTrue(policy['native_aa_preserved_until_activation'])
   self.assertEqual(policy['target_primary_sample_count'],1)
   self.assertEqual(policy['target_primary_aa'],'DLAA' if mode in ('dlaa_k','dlaa_m') else 'DLSS')
   self.assertTrue(policy['secondary_msaa_preserved_until_verified'])
   self.assertFalse(policy['native_msaa_publication_replacement_verified'])
   self.assertIn('scene_only_mip_bias',policy['required_at_activation'])
   self.assertTrue(plan(parse('upscaler='+mode+'\nmip0=reduced'))['reconstruction_policy']['mip0_detail_warning'])
  self.assertEqual(parse('natural=on\nalpha_to_coverage=2')['natural'],'on')
  for mode in ('on','on_boost'):
   for queue in ('0','1','2','3'):
    with self.assertRaises(ValueError):parse('reflex='+mode+'\ngpu_buffered_frames='+queue)
  self.assertEqual(parse('reflex=on\nupscaler=quality_k')['gpu_buffered_frames'],'preserve')
 def test_ads_request_only(self):
  p=plan(parse('ads_mode=custom\nads_scale_pct=70'))
  self.assertEqual(p['input']['ads_multiplier_request'],0.7)
  self.assertFalse(p['input']['engine_application_verified'])
  self.assertIn('ads_mode',p['pending_engine_binding'])
  self.assertIsNone(plan(defaults())['input']['ads_multiplier_request'])
  for setting in ('ads_scale_pct=24','ads_scale_pct=201','ads_mode=on'):
   with self.assertRaises(ValueError):parse(setting)
 def test_individual_quality_and_performance(self):
  from stage import transform_profile,ULTRA_FIELDS
  from apply_profile import prepare
  root=ET.Element('GamerProfile')
  r=ET.SubElement(root,'RenderProfile',{'Quality':'high','DisableLoadingMip0':'0','GPUMaxBufferedFrames':'0','UseMotionBlur':'1','TreeTessellationLevel':'1','AntiAliasingMode':'5','EnableSubResolution':'0'})
  q=ET.SubElement(ET.SubElement(r,'CustomQuality'),'quality',{k:'high' for k in ULTRA_FIELDS})
  raw=ET.tostring(root)
  self.assertEqual(transform_profile(defaults(),raw)[0],raw)
  request=parse('quality_preset=ultra\npostfx_quality=high\ngeometry_quality=veryhigh\nvegetation_quality=ultrahigh\ngpu_buffered_frames=1\nmip0=reduced\nmotion_blur=off\ntree_tessellation=off')
  new,report=prepare(request,raw)
  nr=ET.fromstring(new).find('RenderProfile');nq=nr.find('CustomQuality/quality')
  for field,value in {'Quality':'custom','DisableLoadingMip0':'1','GPUMaxBufferedFrames':'1','UseMotionBlur':'0','TreeTessellationLevel':'0','AntiAliasingMode':'5','EnableSubResolution':'0'}.items():self.assertEqual(nr.get(field),value)
  self.assertEqual(nq.get('GeometryQuality'),'veryhigh')
  self.assertEqual(nq.get('PostFxQuality'),'high')
  self.assertEqual(nq.get('VegetationQuality'),'ultrahigh')
  self.assertEqual(nq.get('TerrainQuality'),'ultrahigh')
  self.assertFalse(report['performance_policy']['performance_gain_measured'])
  self.assertEqual(transform_profile(request,new)[0],new)
  for setting in ('gpu_buffered_frames=4','motion_blur=2','tree_tessellation=yes','mip0=auto','geometry_quality=extreme'):
   with self.assertRaises(ValueError):parse(setting)
  for setting,field in (('gpu_buffered_frames=1','GPUMaxBufferedFrames'),('motion_blur=off','UseMotionBlur'),('tree_tessellation=off','TreeTessellationLevel'),('mip0=reduced','DisableLoadingMip0')):
   broken=ET.fromstring(raw);del broken.find('RenderProfile').attrib[field]
   with self.assertRaisesRegex(ValueError,field):prepare(parse(setting),ET.tostring(broken))
 def test_quality_staging(self):
  from stage import ULTRA_FIELDS
  import json
  with tempfile.TemporaryDirectory() as t:
   p=pathlib.Path(t);f=p/'original.xml'
   root=ET.Element('GamerProfile');r=ET.SubElement(root,'RenderProfile',{'Quality':'high','AlphaToCoverage':'1','AntiAliasingMode':'5'});q=ET.SubElement(ET.SubElement(r,'CustomQuality'),'quality',{**{k:'high' for k in ULTRA_FIELDS},'LightingQuality':'high','DepthPassQuality':'low','ShadowQuality':'high'})
   raw=ET.tostring(root);f.write_bytes(raw)
   out=stage(parse('quality_preset=ultra\nlighting_quality=ultrahigh\nalpha_to_coverage=2'),f,p/'out')
   new=ET.parse(out/'GamerProfile.xml').getroot().find('RenderProfile');nq=new.find('CustomQuality/quality')
   self.assertEqual(new.get('Quality'),'custom');self.assertEqual(new.get('AlphaToCoverage'),'2');self.assertEqual(new.get('AntiAliasingMode'),'5')
   for k in (*ULTRA_FIELDS,'LightingQuality'):self.assertEqual(nq.get(k),'ultrahigh')
   self.assertEqual(nq.get('DepthPassQuality'),'low');self.assertEqual(nq.get('ShadowQuality'),'high');self.assertEqual(f.read_bytes(),raw)
   self.assertFalse(json.loads((out/'plan.json').read_text())['quality_staging']['engine_application_verified'])
   preserve=ET.parse(stage(defaults(),f,p/'preserve')/'GamerProfile.xml').getroot().find('RenderProfile');self.assertEqual(preserve.attrib,r.attrib);self.assertEqual(preserve.find('CustomQuality/quality').attrib,q.attrib)
   del q.attrib['GeometryQuality'];f.write_bytes(ET.tostring(root))
   with self.assertRaises(ValueError):stage(parse('quality_preset=ultra'),f,p/'missing')
   self.assertFalse((p/'missing').exists())
  for value in ('quality_preset=extreme','lighting_quality=ultra','alpha_to_coverage=3'):
   with self.subTest(value=value),self.assertRaises(ValueError):parse(value)
 def test_fov_staging(self):
  with tempfile.TemporaryDirectory() as t:
   import json
   p=pathlib.Path(t);f=p/'original.xml'
   raw=b'<GamerProfile><RenderProfile ResolutionX="3840" ResolutionY="2160" FOVScaleFactor="1.5" AspectRatio="0" UseWidescreenFOV="1"><CustomQuality><quality ResolutionX="1280" ResolutionY="720"/></CustomQuality></RenderProfile></GamerProfile>'
   f.write_bytes(raw)
   preserved=stage(defaults(),f,p/'preserved')
   self.assertEqual(ET.parse(preserved/'GamerProfile.xml').getroot().find('RenderProfile').get('FOVScaleFactor'),'1.5')
   out=stage(parse('fov_mode=custom\nfov_scale_pct=140\nviewmodel_fov=100\naction_fov=requested'),f,p/'custom')
   r=ET.parse(out/'GamerProfile.xml').getroot().find('RenderProfile')
   self.assertEqual(r.get('FOVScaleFactor'),'1.40')
   self.assertEqual(r.get('AspectRatio'),'0')
   self.assertEqual(r.get('UseWidescreenFOV'),'1')
   self.assertEqual(f.read_bytes(),raw)
   report=json.loads((out/'plan.json').read_text())
   self.assertEqual(report['camera']['viewmodel_degrees'],100)
   self.assertTrue(report['camera']['action_fov_pending'])
   self.assertFalse(report['camera']['engine_application_verified'])
   self.assertTrue(report['profile_geometry']['same_aspect_if_both_present'])
   self.assertFalse(report['profile_geometry']['actual_render_resolution_verified'])
 def test_fov_invalid(self):
  for value in ('fov_mode=invalid','fov_scale_pct=99','fov_scale_pct=176','viewmodel_fov=101','viewmodel_fov=125'):
   with self.subTest(value=value),self.assertRaises(ValueError):parse(value)
 def test_fov_missing_profile_attribute(self):
  with tempfile.TemporaryDirectory() as t:
   p=pathlib.Path(t);f=p/'original.xml';f.write_text('<GamerProfile><RenderProfile><CustomQuality><quality/></CustomQuality></RenderProfile></GamerProfile>')
   with self.assertRaises(ValueError):stage(parse('fov_mode=custom'),f,p/'output')
   self.assertFalse((p/'output').exists())
 def test_profile_structure_and_existing_fields(self):
  from stage import transform_profile
  raw=b'<GamerProfile><RenderProfile><CustomQuality><quality/></CustomQuality></RenderProfile></GamerProfile>'
  for bad in (raw.replace(b'</GamerProfile>',b'<RenderProfile/></GamerProfile>'),
              raw.replace(b'</RenderProfile>',b'<CustomQuality/></RenderProfile>'),
              raw.replace(b'<quality/>',b'<quality/><quality/>')):
   with self.assertRaisesRegex(ValueError,'ambiguous'):transform_profile(defaults(),bad)
  for setting,key in (('texture=ultrahigh','TextureQuality'),('mip0=full','DisableLoadingMip0')):
   with self.assertRaisesRegex(ValueError,key):transform_profile(parse(setting),raw)
 def test_profile_edit_report(self):
  from stage import transform_profile
  raw=b'<GamerProfile><RenderProfile Quality="high" DisableLoadingMip0="1" FOVScaleFactor="1.5"><CustomQuality><quality TextureQuality="high"/></CustomQuality></RenderProfile></GamerProfile>'
  s=parse('texture=ultrahigh\nmip0=full\nfov_mode=custom\nfov_scale_pct=175')
  new,report=transform_profile(s,raw)
  self.assertEqual(report['profile_edits'],{
   'render_profile':{'Quality':{'before':'high','after':'custom'},'DisableLoadingMip0':{'before':'1','after':'0'},'FOVScaleFactor':{'before':'1.5','after':'1.75'}},
   'custom_quality':{'TextureQuality':{'before':'high','after':'ultrahigh'}},'engine_application_verified':False})
  same,report=transform_profile(s,new)
  self.assertEqual(same,new)
  self.assertEqual(report['profile_edits']['render_profile'],{})
  self.assertEqual(report['profile_edits']['custom_quality'],{})
 def test_profile_targeted_bytes(self):
  from stage import transform_profile
  raw=(b'\xef\xbb\xbf<?xml version="1.0" encoding="UTF-8"?>\r\n'
       b'<?keep data?>\r\n<GamerProfile>\r\n'
       b' <Other FOVScaleFactor="1.5" Quality="high" />\r\n'
       b" <RenderProfile FOVScaleFactor = '1.5' Quality = 'high' AntiAliasingMode=\"5\" Note=\"a&gt;b\">\r\n"
       b"  <CustomQuality><quality TextureQuality = 'high' Other=\"&#65;\" /></CustomQuality>\r\n"
       b'  <Nested><quality TextureQuality="high"/></Nested>\r\n'
       b' </RenderProfile>\r\n <SoundProfile Language="fran\xc3\xa7ais"/>\r\n</GamerProfile>\r\n')
  s=parse('texture=ultrahigh\nfov_mode=custom\nfov_scale_pct=175')
  expected=raw.replace(b"FOVScaleFactor = '1.5'",b"FOVScaleFactor = '1.75'").replace(b"Quality = 'high' AntiAliasingMode",b"Quality = 'custom' AntiAliasingMode").replace(b"TextureQuality = 'high'",b"TextureQuality = 'ultrahigh'")
  actual,report=transform_profile(s,raw)
  self.assertEqual(actual,expected)
  self.assertEqual(report['profile_write_strategy'],'targeted_attribute_bytes')
  self.assertEqual(transform_profile(s,actual)[0],actual)
  missing=raw.replace(b" Quality = 'high'",b"")
  result,_=transform_profile(s,missing)
  self.assertEqual(result,expected.replace(b" Quality = 'custom'",b"").replace(b'Note="a&gt;b">',b'Note="a&gt;b" Quality="custom">'))
 def test_option_dependencies(self):
  from stage import SCHEMA,DEPENDENT_SETTINGS
  import json
  register=json.loads((ROOT/'docs/project-state.json').read_text(encoding='utf-8'))
  self.assertEqual(register['conditional_settings'],{k:{p:v} for k,(p,v) in DEPENDENT_SETTINGS.items()})
  inactive=plan(defaults())['setting_activity']
  self.assertEqual(set(inactive),set(SCHEMA))
  for child,(parent,value) in DEPENDENT_SETTINGS.items():
   self.assertFalse(inactive[child]['applicable_to_request'])
   self.assertIsNone(inactive[child]['applicable_value'])
   self.assertEqual(inactive[child]['requested'],defaults()[child])
   active=plan({**defaults(),parent:value})['setting_activity'][child]
   self.assertTrue(active['applicable_to_request'])
   self.assertEqual(active['applicable_value'],defaults()[child])
   self.assertFalse(active['game_effect_verified'])
  s=parse('fov_scale_pct=175\nads_scale_pct=70\npeak_nits=1500')
  self.assertEqual(parse(settings_text(s)),s)
  self.assertEqual(plan(s)['setting_activity']['fov_scale_pct']['requested'],175)
 def test_availability_does_not_promote_backend_or_dormant_settings(self):
  from stage import SCHEMA
  requested=parse('fps_overlay=fps\nupscaler=dlaa_k\nfov_scale_pct=175')
  p=plan(requested);a=p['setting_availability']
  self.assertEqual(set(a),set(SCHEMA))
  self.assertEqual(a['fps_overlay']['status'],'experimental')
  self.assertEqual(a['fps_overlay']['scope'],'game_diagnostic_only')
  self.assertTrue(all(x['native_menu_status']=='unavailable' and not x['native_menu_selectable'] and not x['activation_allowed'] for x in a.values()))
  self.assertFalse(a['fov_scale_pct']['applicable_to_request'])
  self.assertEqual(a['fov_scale_pct']['requested'],175)
  self.assertNotIn('resolution_geometry',a['upscaler']['requires'])
  self.assertIn('temporal_contract',a['upscaler']['unverified_dependencies'])
  sr=plan(parse('fps_overlay=fps_latency\nupscaler=quality_k'))['setting_availability']
  self.assertEqual(sr['fps_overlay']['status'],'unavailable')
  self.assertIn('resolution_geometry',sr['upscaler']['requires'])
  self.assertEqual(sr['upscaler']['status'],'unavailable')
  self.assertTrue(all(x['status']=='unavailable' for x in plan(defaults())['setting_availability'].values()))
  self.assertEqual(parse(settings_text(requested)),requested)
 def test_resume_prompt_consistency(self):
  import json
  register=json.loads((ROOT/'docs/project-state.json').read_text(encoding='utf-8'))
  prompt=register['resume_prompt']
  self.assertTrue(prompt.strip())
  self.assertLessEqual(len(prompt),4000)
  self.assertIn('docs/session-handoff.md',prompt)
  handoff=register['handoff']
  self.assertEqual(handoff['latest_verified_ci'],register['verified_ci']['number'])
  for key in ('current','progress','audit_history'):
   self.assertTrue((ROOT/handoff[key]).is_file())
  journal=(ROOT/handoff['audit_history']).read_text(encoding='utf-8')
  current=(ROOT/handoff['current']).read_text(encoding='utf-8')
  for heading in journal.splitlines():
   if heading.startswith('## Pass '):
    self.assertIn('- '+heading[3:],current)
  start='PROMPT DE REPRISE — À COPIER DANS LA PROCHAINE CONVERSATION'
  end='FIN DU PROMPT DE REPRISE'
  for path in ('ETAT_AVANCEMENT.txt','docs/graphics-enhancement-roadmap.md'):
   raw=(ROOT/path).read_text(encoding='utf-8')
   self.assertEqual(raw.count(start),1)
   self.assertEqual(raw.count(end),1)
   self.assertEqual(raw.split(start,1)[1].split(end,1)[0].strip(),prompt)
 def test_menu_generator(self):
  p=ROOT/'menu/Enhanced.lua';original=p.read_bytes();subprocess.run([sys.executable,str(ROOT/'settings/generate_menu.py')],check=True);self.assertEqual(original,p.read_bytes())
if __name__=='__main__':unittest.main(verbosity=2)
