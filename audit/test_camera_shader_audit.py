import struct
import unittest
from camera_shader_audit import inventory, reflection, portable_lzo1x

def fixture(version=0xfffe0500, cls=2, used=2, variable=b"ProjectionMatrix", size=64, second=False):
    # Minimal synthetic RDEF table; no original shader bytecode or offsets.
    r=bytearray(384)
    struct.pack_into("<5I",r,0,1,32,1,56,version)
    struct.pack_into("<6I",r,32,240,2 if second else 1,88,160 if second else 96,0,0)
    struct.pack_into("<8I",r,56,240,0,0,0,0,3,1,0)
    struct.pack_into("<5I",r,88,280,16,size,used,200)
    stride=24 if version&0xffff==0x0400 else 40
    if second:struct.pack_into("<5I",r,88+stride,320,80,64,2,200)
    struct.pack_into("<6H",r,200,cls,3,4,4,0,0)
    provider=b"CViewportShaderParameterProvider\0"
    r[240:240+len(provider)]=provider
    r[280:280+len(variable)+1]=variable+b"\0"
    r[320:320+len(b"ViewMatrix\0")]=b"ViewMatrix\0"
    # Minimal SHDR tag identifies stage, no executable payload.
    shdr=b"SHDR"+struct.pack("<2I",4,(1<<16)|(0x40 if version&0xffff==0x0400 else 0x50))
    rdef=b"RDEF"+struct.pack("<I",len(r))+r
    header=bytearray(40);header[:4]=b"DXBC"
    struct.pack_into("<4I",header,24,40+len(shdr)+len(rdef),2,40,40+len(shdr))
    return bytes(header+shdr+rdef)

class CameraAuditTests(unittest.TestCase):
    def test_matrix_layout_and_metadata_only(self):
        a=inventory([("fixture",fixture())])
        self.assertEqual(len(a["candidate_buffers"]),1)
        row=a["candidate_buffers"][0];self.assertEqual(row["stage"],"vertex")
        self.assertEqual(row["slot"],3);self.assertTrue(row["reference_provider"])
        self.assertEqual(row["matrices"],[dict(name="ProjectionMatrix",offset=16,size=64,storage="rows",used=True,reference_name=True)])
        self.assertFalse(a["activation_allowed"])
        self.assertFalse(a["camera_semantics_verified"])
    def test_columns_unused_and_other_name(self):
        a=inventory([("fixture",fixture(cls=3,used=0,variable=b"CustomViewMatrix"))])
        m=a["candidate_buffers"][0]["matrices"][0]
        self.assertEqual(m["storage"],"columns")
        self.assertFalse(m["used"]);self.assertFalse(m["reference_name"])
    def test_fc4_underscore_name(self):
        m=inventory([('fixture',fixture(variable=b'_ProjectionMatrix',used=0))])['candidate_buffers'][0]['matrices'][0]
        self.assertTrue(m['reference_name']);self.assertFalse(m['used'])
    def test_reject_wrong_types(self):
        for raw in (fixture(cls=1),fixture(size=48),fixture(version=0xfffe0501)):
            self.assertEqual(inventory([("fixture",raw)])["candidate_buffers"],[])
    def test_sm4_and_sm5_distinct_variable_strides(self):
        for version in (0xfffe0400,0xfffe0500):
            row=inventory([("fixture",fixture(version=version,second=True))])["candidate_buffers"][0]
            self.assertEqual([(x["name"],x["offset"]) for x in row["matrices"]],
                             [("ProjectionMatrix",16),("ViewMatrix",80)])
    def test_native_temporal_exact_lookup(self):
        import hashlib
        from unittest.mock import Mock
        from camera_shader_audit import native_temporal_disassembly
        raw=fixture(version=0xfffe0400,second=True)
        sha=hashlib.sha256(raw).hexdigest()
        dis=Mock(return_value="vs_4_0\nret\n")
        targets={sha:("camera","vertex"),"0"*64:("depth","compute")}
        result=native_temporal_disassembly([("a",raw),("b",raw)],dis,targets)
        dis.assert_called_once_with(raw)
        self.assertEqual(result["unmatched"],["depth"])
        self.assertEqual(result["matches"][0]["matching_occurrences"],2)
        self.assertEqual(len(result["matches"][0]["matrix_candidates"][0]["matrices"]),2)
        self.assertFalse(result["activation_allowed"])
        with self.assertRaises(ValueError):
            native_temporal_disassembly([("a",raw)],dis,{sha:("wrong","pixel")})
        result=native_temporal_disassembly([("a",raw)],Mock(side_effect=ValueError("failed")),targets)
        self.assertEqual(result["matches"][0]["status"],"disassembly_failed")
        self.assertIsNone(result["matches"][0]["assembly"])
    def test_present_tail_exact_disassembly(self):
        import hashlib
        from unittest.mock import Mock
        from camera_shader_audit import present_tail_disassembly, PRESENT_TAIL_TARGETS
        self.assertEqual({stage for _,stage in PRESENT_TAIL_TARGETS.values()},{"vertex","pixel"})
        self.assertEqual(len(PRESENT_TAIL_TARGETS),2)
        raw=fixture()
        sha=hashlib.sha256(raw).hexdigest()
        missing="0"*64
        dis=Mock(return_value="vs_5_0\nret\n")
        report=present_tail_disassembly([("fixture.dll",b"PE"+raw),("duplicate",raw)],
                                       dis,{sha:("present_tail_vs","vertex"),missing:("present_tail_ps","pixel")})
        dis.assert_called_once_with(raw)
        self.assertEqual(report["scope"],"private_exact_temporal_disassembly")
        self.assertEqual(report["unmatched_sha256"],[missing])
        self.assertEqual(report["matches"][0]["matching_occurrences"],2)
        self.assertFalse(report["actual_color_source_verified"])
        self.assertFalse(report["last_writer_verified"])
        self.assertFalse(report["activation_allowed"])
    def test_present_tail_binary_sources_are_read_only(self):
        import tempfile
        from pathlib import Path
        from camera_shader_audit import present_tail_binary_resources
        with tempfile.TemporaryDirectory() as tmp:
            dll=Path(tmp)/"local.dll"
            payload=b"PE"+fixture()
            dll.write_bytes(payload)
            row=list(present_tail_binary_resources([dll]))
            self.assertTrue(row[0][0].startswith("local.dll:"))
            self.assertNotIn(tmp,row[0][0])
            self.assertEqual(row[0][1],payload)
            self.assertEqual(dll.read_bytes(),payload)
    def test_sampling_operand_association_and_exact_runtime_join(self):
        from camera_shader_audit import sampling_instruction_leads,replay_sampling
        asm=("ps_5_0\n"
             "sample_indexable(texture2d)(float,float,float,float) r0.xyzw, v0.xyxx, t7.xyzw, s3\n"
             "12: sample r1.xyzw, l(0,1,0,0), t7.xyzw, s3\n"
             "sample_l r2.xyzw, v1.xyxx, t8.xyzw, s3, l(0)\n"
             "sample r3.xyzw, v1.xyxx, t[r0.x].xyzw, s3\n"
             "// sample r0, v0, t2, s2\n"
             "ret\n")
        leads=sampling_instruction_leads(asm)
        self.assertEqual(leads["unresolved_sampling_instructions"],1)
        self.assertEqual(leads["pairs"],[
            {"sampler_slot":3,"texture_slot":7,"operation":"sample","instructions":2},
            {"sampler_slot":3,"texture_slot":8,"operation":"sample_l","instructions":1}])
        sha="a"*64
        report={"schema":1,"scope":"private_active_pixel_and_static_vertex_candidates",
                "private_original_disassembly":True,"matches":[{"sha256":sha,"status":"ready","assembly":asm}]}
        sampling={"sha256":sha,"ordinal":42,"samplers":[{"slot":3},{"slot":7}],
                  "textures":[{"slot":7},{"slot":3}]}
        out=replay_sampling(report,sampling,"b"*64)
        self.assertTrue(out["pairs"][0]["both_descriptors_observed"])
        self.assertFalse(out["pairs"][1]["both_descriptors_observed"])
        self.assertFalse(out["exclusive_sampler_use_verified"])
        self.assertFalse(out["activation_allowed"])
        self.assertNotIn("assembly",out)
        with self.assertRaises(ValueError):replay_sampling(report,{**sampling,"sha256":"c"*64},"b"*64)
        report["matches"]*=2
        with self.assertRaises(ValueError):replay_sampling(report,sampling,"b"*64)
        with self.assertRaises(ValueError):sampling_instruction_leads("vs_5_0\nret\n")

    def test_sampler_policy_descriptor_exclusions(self):
        from camera_shader_audit import sampler_policy_leads
        row={"sampler_slot":3,"texture_slot":7,"operation":"sample",
             "sampler":{"filter":0x55},"texture":{"view_mips":5},"both_descriptors_observed":True}
        lead=sampler_policy_leads([row],0)[0]
        self.assertTrue(lead["descriptor_candidate"])
        self.assertFalse(lead["activation_allowed"])
        self.assertFalse(lead["material_role_verified"])
        for changed in ({"sampler":{"filter":0xd5}},{"sampler":{"filter":0x15}},
                        {"texture":{"view_mips":1}},{"operation":"sample_l"},
                        {"both_descriptors_observed":False}):
            self.assertFalse(sampler_policy_leads([{**row,**changed}],0)[0]["descriptor_candidate"])
        self.assertFalse(sampler_policy_leads([row],1)[0]["descriptor_candidate"])
        shared={**row,"texture_slot":8,"texture":{"view_mips":1}}
        self.assertFalse(sampler_policy_leads([row,shared],0)[0]["descriptor_candidate"])

    def test_active_motion_archive_join(self):
        import hashlib
        from unittest.mock import Mock,patch
        from camera_shader_audit import active_motion_audit,pixel_assembly_leads
        raw=b"x"*32;sha=hashlib.sha256(raw).hexdigest()
        active={sha:{"draws":3,"first_ordinal":10,"fullscreen_ordinal":0},"0"*64:{"draws":1}}
        row={"sha256":sha,"stage":"pixel","file_offset":"0x0","size":32,"bindings":[]}
        asm="ps_4_0\ndcl_input_ps_siv linear noperspective v0.xy, position\ndcl_input_ps linear v5.xyz\ndcl_output o0.xyzw\ndcl_output o1.xy\ndiv r0.xy, v5.xyxx, v5.zzzz\nret\n"
        dis=Mock(return_value=asm)
        with patch("camera_shader_audit.inspector.inspect",return_value=[row]):
            result=active_motion_audit([("a",raw),("b",raw)],active,dis)
        dis.assert_called_once_with(raw)
        self.assertEqual(result["unmatched_active_pixels"],["0"*64])
        self.assertEqual(result["matches"][0]["matching_occurrences"],2)
        self.assertEqual(result["matches"][0]["leads"]["two_channel_targets"],[1])
        self.assertTrue(result["matches"][0]["leads"]["position_input"])
        self.assertTrue(result["matches"][0]["leads"]["perspective_divide_instruction"])
        self.assertFalse(result["writer_identity_verified"])
        self.assertFalse(result["activation_allowed"])
    def test_active_motion_partial_budgets(self):
        import hashlib
        from unittest.mock import Mock,patch
        from camera_shader_audit import active_motion_audit
        p=b"p"*32;v=b"v"*32;w=b"w"*32
        ps,vs,ws=(hashlib.sha256(x).hexdigest() for x in (p,v,w))
        def shader(raw):
            sha=hashlib.sha256(raw).hexdigest()
            return [{"sha256":sha,"stage":"pixel" if raw==p else "vertex",
                     "file_offset":"0x0","size":32,"bindings":[] if raw==p else [
                     {"name":"CViewportShaderParameterProvider","type":0,"slot":0,"count":1}]}]
        def reflect(raw,key):
            if raw==w:raise ValueError("bad reflection")
            return [{"buffer":"CViewportShaderParameterProvider","slot":0,"buffer_bytes":928,
                     "matrices":[{"name":"_ViewRotProjectionMatrix","offset":704,"storage":"columns","used":True}]}]
        with patch("camera_shader_audit.inspector.inspect",side_effect=shader),patch("camera_shader_audit.inspect_resource",side_effect=reflect):
            result=active_motion_audit([("bad",w),("vertex",v),("pixel",p)],{ps:{"draws":1}},
                Mock(return_value="ps_4_0\ndcl_output o0.xy\nret\n"),vertex_limit=0,assembly_limit=0)
        self.assertEqual(result["vertex_reflection_error_count"],1)
        self.assertEqual(result["vertex_candidates_omitted"],1)
        self.assertFalse(result["vertex_inventory_complete"])
        self.assertFalse(result["pixel_assembly_complete"])
        self.assertEqual(result["matches"][0]["status"],"assembly_budget_exceeded")
        self.assertEqual(result["matches"][0]["leads"]["two_channel_targets"],[0])
        self.assertIsNone(result["matches"][0]["assembly"])
        self.assertFalse(result["activation_allowed"])
    def test_active_report_zip_and_duplicate(self):
        import json,tempfile,zipfile
        from pathlib import Path
        from camera_shader_audit import read_active_pixels
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"capture.zip"
            row={"sha256":"a"*64,"draws":4,"first_ordinal":10,"fullscreen_ordinal":0}
            report={"schema":1,"observed_draws":4,"rows":[row]}
            with zipfile.ZipFile(p,"w") as z:z.writestr("capture.json.active.json",json.dumps(report))
            active,digest=read_active_pixels(p)
            self.assertEqual(active["a"*64]["draws"],4)
            self.assertEqual(len(digest),64)
            report["rows"].append(row)
            with zipfile.ZipFile(p,"w") as z:z.writestr("capture.json.active.json",json.dumps(report))
            with self.assertRaises(ValueError):read_active_pixels(p)
    def test_bad_table(self):
        with self.assertRaises(ValueError):reflection(b"\0"*4,[])
    def test_corpus_entry_recovery_is_opt_in(self):
        import tempfile
        from pathlib import Path
        from unittest.mock import patch
        from camera_shader_audit import archive_resources
        with tempfile.TemporaryDirectory() as d:
            fat=Path(d)/"fixture.fat"
            fat.with_suffix(".dat").write_bytes(b"abcdwxyz")
            # Three flat records, middle uses unsupported compression.
            entries=[(1,0,0,0,4),(2,0,2,0,4),(3,0,0,1,4)]
            fat.write_bytes(struct.pack("<6I",0x46415432,9,0,0,0,len(entries))+
                b"".join(struct.pack("<5I",*e) for e in entries)+bytes(8))
            with patch("camera_shader_audit.runpy.run_path",return_value={"decompress":lambda data,size:data}):
                with self.assertRaises(ValueError):list(archive_resources(fat))
                reasons=[]
                rows=list(archive_resources(fat,on_entry_error=reasons.append))
                self.assertEqual([data for _,data in rows],[b"abcd",b"wxyz"])
                self.assertEqual(reasons,["unsupported FAT entry compression"])
    def test_index_diagnostic_does_not_guess_subarchive_layout(self):
        import tempfile
        from pathlib import Path
        from camera_shader_audit import archive_index_diagnostic, archive_resources
        with tempfile.TemporaryDirectory() as d:
            fat=Path(d)/"fixture.fat"
            fat.with_suffix(".dat").write_bytes(b"abcd")
            fat.write_bytes(struct.pack("<6I",0x46415432,9,769,0,1,1)+bytes(28))
            result=archive_index_diagnostic(fat)
            self.assertFalse(result["flat_v9_supported"])
            self.assertEqual(result["subarchives"],1)
            with self.assertRaises(ValueError):list(archive_resources(fat))
            fat.write_bytes(struct.pack("<6I",0x46415432,9,769,0,0,1)+
                struct.pack("<5I",1,2,0,0,129*1024**2)+bytes(8))
            result=archive_index_diagnostic(fat)
            self.assertTrue(result["flat_v9_supported"])
            self.assertEqual(result["large_entries"],1)
            self.assertFalse(result["large_entry_examples"][0]["inside_dat"])
            with self.assertRaises(ValueError):list(archive_resources(fat,max_entry=512*1024**2))

    def test_fc4_v9_subfat_corpus_only_exact_framing(self):
        import tempfile
        from pathlib import Path
        from unittest.mock import patch
        from camera_shader_audit import archive_index_diagnostic, archive_resources
        def entry(identity,offset):
            return struct.pack("<5I",identity,0,4<<2,offset>>2,((offset&3)<<30)|4)
        # One root record, two sub-index blocks, three child entries.
        root=entry(1,0)
        trailer=bytes(8)+struct.pack("<I",2)+entry(2,4)+entry(3,8)+struct.pack("<I",1)+entry(4,12)
        header=struct.pack("<6I",0x46415432,9,769,3,2,1)
        good=header+root+trailer
        self.assertEqual(len(good),32+20*4+4*2)
        with tempfile.TemporaryDirectory() as directory:
            fat=Path(directory)/"fcc_main.fat"
            fat.with_suffix(".dat").write_bytes(b"abcdefghijklmnop")
            fat.write_bytes(good)
            with patch("camera_shader_audit.runpy.run_path",return_value={"decompress":lambda data,size:data}):
                with self.assertRaises(ValueError):list(archive_resources(fat))
                with self.assertRaises(ValueError):list(archive_resources(fat,allow_subfat=True))
                errors=[]
                rows=list(archive_resources(fat,on_entry_error=errors.append,allow_subfat=True))
                self.assertEqual([data for _,data in rows],[b"abcd",b"efgh",b"ijkl",b"mnop"])
                self.assertEqual(errors,[])
                diag=archive_index_diagnostic(fat)
                self.assertFalse(diag["flat_v9_supported"])
                self.assertTrue(diag["subfat_v9_supported"])
                self.assertEqual(diag["validated_index_entries"],4)
                self.assertEqual(diag["subfat_expected_bytes"],len(good))
                # Reject malformed structure before yielding even root data.
                variants=[good[:-1],good+b"\0",good[:44]+b"\1"+good[45:],
                          good[:52]+struct.pack("<I",4)+good[56:],
                          good[:12]+struct.pack("<I",4)+good[16:],
                          good[:8]+struct.pack("<I",1025)+good[12:]]
                for bad in variants:
                    fat.write_bytes(bad)
                    with self.assertRaises(ValueError):
                        next(archive_resources(fat,on_entry_error=errors.append,allow_subfat=True))
                    self.assertFalse(archive_index_diagnostic(fat)["subfat_v9_supported"])
                # A structurally sized but excessive empty block count is
                # refused before allocating the range table.
                fat.write_bytes(struct.pack("<6I",0x46415432,9,769,0,4097,0)+bytes(8+4*4097))
                with self.assertRaises(ValueError):
                    next(archive_resources(fat,on_entry_error=errors.append,allow_subfat=True))
                self.assertFalse(archive_index_diagnostic(fat)["subfat_v9_supported"])
                # Same identity across root and child remains an incomplete
                # census, never silently deduplicated as complete.
                fat.write_bytes(good[:-20]+entry(1,12))
                rows=list(archive_resources(fat,on_entry_error=errors.append,allow_subfat=True))
                self.assertEqual(len(rows),3)
                self.assertEqual(errors,["duplicate FAT identity"])

    def test_portable_lzo(self):
        # 4 literals followed by length-3 overlapping M2 backreference.
        raw=bytes([21])+b"abcd"+bytes([64,0,17,0,0])
        self.assertEqual(portable_lzo1x(raw,7),b"abcdddd")
        for damaged,size in ((raw[:-1],7),(raw+b"x",7),(raw,6),(raw,8)):
            with self.assertRaises(ValueError):portable_lzo1x(damaged,size)
    def test_publication_reverse_lookup(self):
        import hashlib
        from unittest.mock import patch
        from camera_shader_audit import publication_migoto_map, migoto_hash
        raw=b"prefixab";sha=hashlib.sha256(b"ab").hexdigest()
        row=dict(sha256=sha,stage="pixel",file_offset="0x6",size=2)
        with patch("camera_shader_audit.inspector.inspect",return_value=[row]):
            result=publication_migoto_map([("a",raw),("b",raw)],{sha:"producer","missing":"final_blit"})
        self.assertEqual(result["matches"][0]["fnv64"],migoto_hash(b"ab"))
        self.assertEqual(result["matches"][0]["resource_count"],2)
        self.assertEqual(result["unmatched"],["missing"])
        self.assertFalse(result["activation_allowed"])
        self.assertFalse(result["global_collision_check_performed"])
    def test_publication_disassembly_exact_identity(self):
        import hashlib
        from unittest.mock import patch,Mock
        from camera_shader_audit import publication_disassembly,migoto_hash
        raw=b"prefixab";sha=hashlib.sha256(b"ab").hexdigest()
        row=dict(sha256=sha,stage="pixel",file_offset="0x6",size=2,bindings=[])
        keys={"a":("producer",sha,migoto_hash(b"ab"))}
        dis=Mock(return_value="synthetic assembly")
        with patch("camera_shader_audit.inspector.inspect",return_value=[row]):
            result=publication_disassembly([("ignored",raw),("a",raw)],dis,keys)
            dis.assert_called_once_with(b"ab")
            self.assertFalse(result["activation_allowed"])
            self.assertEqual(result["matches"][0]["assembly"],"synthetic assembly")
            with self.assertRaises(ValueError):publication_disassembly([("a",b"prefixac")],dis,keys)
            with self.assertRaises(ValueError):publication_disassembly([],dis,keys)
    def test_native_msaa_disassembly(self):
        import hashlib
        from unittest.mock import patch,Mock
        from camera_shader_audit import native_msaa_disassembly,migoto_hash
        raw=b"prefixab";sha=hashlib.sha256(b"ab").hexdigest()
        row=dict(sha256=sha,stage="pixel",file_offset="0x6",size=2,bindings=[])
        dis=Mock(return_value="synthetic assembly")
        with patch("camera_shader_audit.inspector.inspect",return_value=[row]):
            result=native_msaa_disassembly([("a",raw),("b",raw)],dis,target=sha,expected_size=2)
            dis.assert_called_once_with(b"ab")
            self.assertEqual(result["matching_occurrences"],2)
            self.assertEqual(result["matches"][0]["fnv64"],migoto_hash(b"ab"))
            self.assertFalse(result["activation_allowed"])
            for invalid in (b"prefixac",b"prefixa"):
                with self.assertRaises(ValueError):native_msaa_disassembly([("a",invalid)],dis,target=sha,expected_size=2)
            with self.assertRaises(ValueError):native_msaa_disassembly([],dis,target=sha,expected_size=2)
    def test_duplicate(self):
        self.assertEqual(len(inventory([("fixture",fixture()),("fixture",fixture())])["candidate_buffers"]),1)

if __name__=="__main__":
    unittest.main()


class RejectedVertexAuditTests(unittest.TestCase):
    def test_exact_existing_report_join(self):
        import hashlib,json,tempfile
        from pathlib import Path
        from unittest.mock import Mock
        from camera_shader_audit import rejected_vertex_targets,rejected_vertex_disassembly
        raw=fixture()
        sha=hashlib.sha256(raw).hexdigest()
        missing="0"*64
        def witness(h):
            return f"rejected_vs_reason_2_sha_{h} pid=123 tid=456 value=0x00000001"
        report={"schema":1,"scope":"private functional trial status only",
                "logs":{"trial.ngx-trial.log":["fc4_ngx_auto_attach_ready",witness(sha),witness(sha),witness(missing)]}}
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/"trial-report.json"
            path.write_text(json.dumps(report),encoding="utf-8")
            targets,digest=rejected_vertex_targets(path)
            self.assertEqual(set(targets),{sha,missing})
            self.assertEqual(digest,hashlib.sha256(path.read_bytes()).hexdigest())
        dis=Mock(return_value="vs_5_0\nret\n")
        result=rejected_vertex_disassembly([("one",raw),("two",raw),("unrelated",fixture(cls=3))],targets,dis)
        dis.assert_called_once_with(raw)
        self.assertEqual(result["scope"],"private_exact_rejected_vertex_disassembly")
        self.assertEqual(result["unmatched_sha256"],[missing])
        self.assertEqual(result["matches"][0]["matching_occurrences"],2)
        self.assertFalse(result["activation_allowed"])

    def test_malformed_or_oversized_witness(self):
        import json,tempfile
        from pathlib import Path
        from camera_shader_audit import rejected_vertex_targets
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/"trial-report.json"
            for lines in ([],["rejected_vs_reason_2_sha_bad"],
                          [f"rejected_vs_reason_2_sha_{n:064x} pid=1 tid=2 value=0x00000001" for n in range(9)]):
                path.write_text(json.dumps({"schema":1,"scope":"private functional trial status only",
                    "logs":{"trial.ngx-trial.log":lines}}),encoding="utf-8")
                with self.assertRaises(ValueError):rejected_vertex_targets(path)
