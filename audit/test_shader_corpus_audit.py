import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
import shader_corpus_audit as audit


class CorpusTests(unittest.TestCase):
    def test_base_patch_dlc_dedup_and_incomplete(self):
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory)
            paths=[root/"base.fat",root/"patch.fat",root/"dlc"/"yetis.fat"]
            for p in paths:
                p.parent.mkdir(exist_ok=True)
                p.touch()
            rows=[{"sha256":"a"*64,"stage":"vertex","size":32},{"sha256":"b"*64,"stage":"pixel","size":32}]
            class Analyzer:
                def classify(self,row,raw):
                    return {"class":"camera_projection_candidate" if row["stage"]=="vertex" else "unknown","reflection":True}
            def resources(path,on_entry_error=None,*,allow_subfat=False):
                self.assertTrue(allow_subfat)
                if path.name=="patch.fat":
                    raise ValueError("unsupported")
                yield "key",path.name
            def shaders(data):
                yield rows[0],b""
                if data=="yetis.fat":
                    yield rows[1],b""
            with patch.object(audit,"archive_resources",side_effect=resources),patch.object(audit,"shaders",side_effect=shaders):
                report=audit.scan(root,Analyzer())
            self.assertEqual(report["unique_shaders"],2)
            self.assertEqual(report["unknown_or_unproven"],1)
            self.assertEqual(report["candidate_classified_pct"],50)
            self.assertFalse(report["complete_supported_archive_scan"])
            self.assertEqual(report["shaders"][0]["archives"],["base.fat","dlc/yetis.fat"])
            self.assertFalse(report["activation_allowed"])
            summary=audit.compact_summary(report,["a"*64,"c"*64])
            self.assertEqual(summary["requested_blockers"],2)
            self.assertEqual(summary["missing_blockers"],["c"*64])
            self.assertEqual(summary["blocker_matches"][0]["sha256"],"a"*64)
            self.assertEqual(summary["by_stage"]["vertex"]["classes"]["camera_projection_candidate"],1)
            self.assertNotIn("shaders",summary)
            self.assertNotIn("unknown_sha256",summary)
            self.assertFalse(summary["activation_allowed"])
            with patch.object(audit,"archive_resources",side_effect=resources),patch.object(audit,"shaders",side_effect=shaders):
                subset=audit.scan(root,Analyzer(),paths=[paths[0]])
            self.assertTrue(subset["selected_archives_scan_complete"])
            self.assertFalse(subset["complete_supported_archive_scan"])
            self.assertEqual(subset["archive_scope"],"selected_archives_only")
            self.assertFalse(audit.compare(report,subset)["same_archive_scope"])
            def recovered(path,on_entry_error=None,*,allow_subfat=False):
                self.assertTrue(allow_subfat)
                on_entry_error("unsupported FAT entry compression")
                yield "key","base.fat"
            with patch.object(audit,"archive_resources",side_effect=recovered),patch.object(audit,"shaders",side_effect=shaders):
                partial=audit.scan(root,Analyzer(),paths=[paths[0]])
            self.assertEqual(partial["unique_shaders"],1)
            self.assertFalse(partial["selected_archives_scan_complete"])
            self.assertEqual(partial["archives"][0]["skipped_entries"],1)
            self.assertEqual(partial["errors"][0]["reasons"],{"unsupported FAT entry compression":1})
            changed={**report,"shaders":[{**report["shaders"][0],"classification":{"class":"unknown"}}]}
            delta=audit.compare(report,changed)
            self.assertEqual(delta["removed"],["b"*64])
            self.assertEqual(delta["changed"][0]["after"],"unknown")


    def test_scan_identity_detects_changed_source_or_analyzer(self):
        with tempfile.TemporaryDirectory() as directory:
            exe=Path(directory)/"offline_shader_corpus.exe"
            exe.write_bytes(b"original")
            identity=audit.analyzer_identity(exe)
            self.assertEqual(identity["bytes"],8)
            with patch.object(audit,"clean_source_commit",return_value="a"*40):
                audit.verify_scan_identity(exe.parent,exe,"a"*40,identity)
                exe.write_bytes(b"modified")
                with self.assertRaises(ValueError):
                    audit.verify_scan_identity(exe.parent,exe,"a"*40,identity)
            with patch.object(audit,"clean_source_commit",return_value="b"*40):
                with self.assertRaises(ValueError):
                    audit.verify_scan_identity(exe.parent,exe,"a"*40,identity)
            exe.write_bytes(b"")
            with self.assertRaises(ValueError):audit.analyzer_identity(exe)

    def test_clean_source_requires_valid_head_and_no_tracked_changes(self):
        from subprocess import CompletedProcess
        def result(value):
            return CompletedProcess([],0,stdout=value,stderr="")
        with patch.object(audit.subprocess,"run",side_effect=[result("a"*40+"\n"),result("")]):
            self.assertEqual(audit.clean_source_commit(Path(".")),"a"*40)
        with patch.object(audit.subprocess,"run",side_effect=[result("a"*40),result(" M tracked.cpp")]):
            with self.assertRaises(ValueError):audit.clean_source_commit(Path("."))
        with patch.object(audit.subprocess,"run",return_value=result("invalid")):
            with self.assertRaises(ValueError):audit.clean_source_commit(Path("."))

    def test_exact_camera_candidate_is_counted_separately(self):
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory)
            fat=root/"base.fat"
            fat.touch()
            row={"sha256":"a"*64,"stage":"vertex","size":32}
            meta={"class":"hash_dependent_camera_candidate","reflection":True,
                  "generic_camera_rows":False,"hash_dependent_camera_rows":True}
            class Analyzer:
                def classify(self,row,raw):
                    return meta
            with patch.object(audit,"archive_resources",return_value=[("key",b"")]),patch.object(audit,"shaders",return_value=[(row,b"")]):
                report=audit.scan(root,Analyzer())
            self.assertIn(meta["class"],audit.CLASSES)
            self.assertEqual(report["hash_dependent"],1)
            self.assertEqual(report["unknown_or_unproven"],0)
            self.assertEqual(report["candidate_classified_pct"],100)
            self.assertFalse(report["raster_admission_verified"])
            self.assertFalse(report["activation_allowed"])
            summary=audit.compact_summary(report,[row["sha256"]])
            self.assertEqual(summary["by_stage"]["vertex"]["classes"][meta["class"]],1)
            self.assertTrue(summary["blocker_matches"][0]["classification"]["hash_dependent_camera_rows"])
            self.assertFalse(summary["blocker_matches"][0]["classification"]["generic_camera_rows"])

    def test_digest_exception_review_never_removes_exceptions(self):
        cases=[("hash_dependent_material_candidate",{"native_parity_plain_runtime_candidate_bytes":272}),
               ("hash_dependent_material_candidate",{"native_parity_chroma_sink":True,"native_parity_dither":True}),
               ("hash_dependent_motion_candidate",{"mixed_motion_strict_chroma":True}),
               ("hash_dependent_camera_candidate",{}),
               ("hash_dependent_material_candidate",{"native_parity_plain_runtime_candidate_bytes":True})]
        rows=[{"sha256":str(i)*64,"stage":"pixel","bytes":32,"archives":[],
               "classification":{"class":cls,**meta}} for i,(cls,meta) in enumerate(cases)]
        result=audit.compact_summary({"shaders":rows,"activation_allowed":False})["digest_exception_review"]
        self.assertEqual(result["counts"],{"plain_structural_replacement_candidate":1,
            "dither_live_binding_proof_required":1,"motion_producer_and_live_target_proof_required":1,
            "exact_exception_still_required_or_unmeasured":2})
        self.assertEqual(result["exceptions_removed"],0)
        self.assertFalse(result["runtime_replacement_verified"])

    def test_unclassified_parity_output_shapes(self):
        def row(sha,n,cls="unknown"):
            return {"sha256":sha*64,"stage":"pixel","bytes":32,"archives":[],
                    "classification":{"class":cls,"native_parity_structural_candidate":True,
                        "material_refusal":6,"outputs":[{"index":i,"register":i,"mask":15,"system":64,
                                                         "type":3,"stream":0} for i in range(n)]}}
        four,five,other,known=row("a",4),row("b",5),row("c",4),row("d",4,"hash_dependent_material_candidate")
        other["classification"]["outputs"][3]["index"]=2
        missing=row("e",4)
        del missing["classification"]["outputs"]
        summary=audit.compact_summary({"shaders":[four,five,other,known,missing],"activation_allowed":False})
        group=summary["by_stage"]["pixel"]
        self.assertEqual(group["native_parity_candidates"],5)
        self.assertEqual(group["unclassified_parity_output_shapes"],{"mrt4_float4":1,"mrt5_float4":1,"other_or_unavailable":2})
        self.assertEqual(group["unclassified_parity_refusals"],{"6":4})
        self.assertFalse(summary["activation_allowed"])

    def test_mrt4_buffers_require_full_joined_proof(self):
        rows=[]
        for i,(n,sink,proof) in enumerate(((4,True,1),(4,True,5),(4,True,None),
                                           (5,True,1),(4,False,1),(4,True,True),(4,True,99))):
            meta={"class":"unknown","native_parity_structural_candidate":True,"native_parity_chroma_sink":sink,
                  "outputs":[{"index":j,"register":j,"mask":15,"system":64,"type":3,"stream":0} for j in range(n)]}
            if proof is not None:
                meta["native_parity_chroma_buffers"]=proof
            rows.append({"sha256":str(i)*64,"stage":"pixel","bytes":32,"archives":[],"classification":meta})
        summary=audit.compact_summary({"shaders":rows,"activation_allowed":False},["0"*64])
        group=summary["by_stage"]["pixel"]
        self.assertEqual(group["parity_mrt4_chroma_sink_candidates"],5)
        self.assertEqual(group["parity_mrt4_buffer_candidates"],1)
        self.assertEqual(group["parity_mrt4_buffer_results"],{"passed":1,"camera":1,"unavailable":3})
        self.assertEqual(summary["blocker_matches"][0]["classification"]["native_parity_chroma_buffers"],1)
        self.assertFalse(summary["activation_allowed"])

    def test_mrt4_chroma_sink_requires_full_signature(self):
        rows=[]
        for sha,n,structural,sink in (("a",4,True,True),("b",5,True,True),("c",4,False,True),("d",4,True,False)):
            meta={"class":"unknown","native_parity_structural_candidate":structural,"native_parity_chroma_sink":sink,
                  "outputs":[{"index":i,"register":i,"mask":15,"system":64,"type":3,"stream":0} for i in range(n)]}
            rows.append({"sha256":sha*64,"stage":"pixel","bytes":32,"archives":[],"classification":meta})
        summary=audit.compact_summary({"shaders":rows,"activation_allowed":False},["a"*64])
        self.assertEqual(summary["by_stage"]["pixel"]["parity_mrt4_chroma_sink_candidates"],1)
        self.assertTrue(summary["blocker_matches"][0]["classification"]["native_parity_chroma_sink"])
        self.assertFalse(summary["activation_allowed"])

    def test_structured_branch_metadata(self):
        rows=[]
        for sha,passed,branch in (("a",True,True),("b",True,False),("c",False,True),("d",True,None)):
            meta={"class":"unknown","native_parity_structural_candidate":passed}
            if branch is not None:
                meta["native_parity_structured_branch"]=branch
            rows.append({"sha256":sha*64,"stage":"pixel","bytes":32,"archives":[],"classification":meta})
        summary=audit.compact_summary({"shaders":rows,"activation_allowed":False},["a"*64])
        self.assertEqual(summary["by_stage"]["pixel"]["parity_structured_branch_candidates"],1)
        self.assertTrue(summary["blocker_matches"][0]["classification"]["native_parity_structured_branch"])
        self.assertFalse(summary["activation_allowed"])

    def test_structured_loop_metadata(self):
        rows=[]
        for sha,candidate,loop in (("a",True,True),("b",True,False),("c",False,True)):
            rows.append({"sha256":sha*64,"stage":"pixel","bytes":32,"archives":["base.fat"],
                         "classification":{"class":"unknown","native_parity_structural_candidate":candidate,
                                           "native_parity_structured_loop":loop,"native_parity_attempted":True}})
        report={"shaders":rows,"activation_allowed":False}
        summary=audit.compact_summary(report,["a"*64])
        self.assertEqual(summary["by_stage"]["pixel"]["native_parity_candidates"],2)
        self.assertEqual(summary["by_stage"]["pixel"]["parity_structured_loop_candidates"],1)
        self.assertTrue(summary["blocker_matches"][0]["classification"]["native_parity_structured_loop"])
        self.assertFalse(summary["activation_allowed"])

    def test_mixed_motion_is_separate(self):
        row={"sha256":"a"*64,"stage":"pixel","bytes":32,"archives":["base.fat"],
             "classification":{"class":"unknown","native_parity_structural_candidate":False,
                               "mixed_motion_current_isolated":True,"mixed_motion_previous_uv":True,"mixed_motion_output_mask":15,"mixed_motion_constant_zw":True,"native_parity_attempted":True}}
        summary=audit.compact_summary({"shaders":[row],"activation_allowed":False},["a"*64])
        self.assertEqual(summary["by_stage"]["pixel"]["mixed_motion_current_isolated_candidates"],1)
        self.assertEqual(summary["by_stage"]["pixel"]["mixed_motion_previous_uv_candidates"],1)
        self.assertEqual(summary["by_stage"]["pixel"]["mixed_motion_constant_zw_candidates"],1)
        failed={**row,"sha256":"b"*64,"classification":{"class":"unknown","mixed_motion_output_mask":15,"mixed_motion_failure_opcode":"mov"}}
        groups=audit.compact_summary({"shaders":[row,failed]})["by_stage"]["pixel"]
        self.assertEqual(groups["mixed_motion_failure_opcodes"],{"mov":1})
        self.assertEqual(groups["mixed_motion_constant_zw_candidates"],1)
        self.assertTrue(summary["blocker_matches"][0]["classification"]["mixed_motion_previous_uv"])
        self.assertEqual(summary["by_stage"]["pixel"]["native_parity_candidates"],0)
        self.assertTrue(summary["blocker_matches"][0]["classification"]["mixed_motion_current_isolated"])
        self.assertFalse(summary["activation_allowed"])


if __name__=="__main__":
    unittest.main()
