import struct
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
import hashlib
from game_preflight import imports, inventory, inspect_pe, REQUIRED, engine_linkage, RESOLVE, TXAA_NAME, read_startup_rvas, read_txaa_stack, read_txaa_coverage, summarize_txaa_coverage, TXAA_COVERAGE_COLUMNS, TXAA_VIEW_COLUMNS, read_txaa_views, summarize_txaa_views

def fixture(symbol=b"D3D11CreateDevice", delay=False, x86=False, library=b"d3d11.dll"):
    opt_size, dir_start = (224, 96) if x86 else (240, 112)
    d=bytearray(0x800)
    d[:2]=b"MZ"
    struct.pack_into("<I",d,0x3c,0x80)
    d[0x80:0x84]=b"PE\0\0"
    struct.pack_into("<HHIIIHH",d,0x84,0x14c if x86 else 0x8664,1,0,0,0,opt_size,0)
    opt=0x98
    struct.pack_into("<H",d,opt,0x10b if x86 else 0x20b)
    if x86:
        struct.pack_into("<I",d,opt+28,0x400000)
    else:
        struct.pack_into("<Q",d,opt+24,0x140000000)
    struct.pack_into("<I",d,opt+60,0x200)
    struct.pack_into("<I",d,opt+dir_start-4,16)
    struct.pack_into("<II",d,opt+dir_start+8*(13 if delay else 1),0x1000,64 if delay else 40)
    struct.pack_into("<IIII",d,opt+opt_size+8,0x600,0x1000,0x600,0x200)
    if delay:
        struct.pack_into("<8I",d,0x200,1,0x1080,0,0x10a0,0x10a0,0,0,0)
    else:
        struct.pack_into("<5I",d,0x200,0x10a0,0,0,0x1080,0x10a0)
    d[0x280:0x280+len(library)+1]=library+b"\0"
    struct.pack_into("<II" if x86 else "<QQ",d,0x2a0,0x10c0,0)
    d[0x2c2:0x2c2+len(symbol)]=symbol
    return bytes(d)

def exported_fixture(forward=False):
    d=bytearray(fixture())
    opt=0x98
    struct.pack_into('<I',d,opt+240+36,0x60000020)
    # Export directory at RVA 0x1200, raw 0x400.
    struct.pack_into('<II',d,opt+112,0x1200,0x100)
    struct.pack_into('<IIHHIIIIIII',d,0x400,0,0,0,0,0,7,1,1,0x1240,0x1244,0x1248)
    struct.pack_into('<IIH',d,0x440,0x1280 if forward else 0x1400,0x1250,0)
    name=RESOLVE.encode()+b'\0'
    d[0x450:0x450+len(name)]=name
    if forward:d[0x480:0x48c]=b'other.Func\0\0'
    # RUNTIME_FUNCTION covers the executable return location.
    struct.pack_into('<II',d,opt+112+8*3,0x1300,12)
    struct.pack_into('<III',d,0x500,0x1400,0x1450,0x1500)
    return bytes(d)

class Tests(unittest.TestCase):
    def test_txaa_iat_candidates(self):
        d=bytearray(fixture(RESOLVE.encode(),library=TXAA_NAME.encode()))
        struct.pack_into('<I',d,0x98+240+36,0x60000020)
        # One indirect call and one possible tail jump into the same IAT.
        for raw,op in ((0x600,0x15),(0x610,0x25),(0x620,0x15)):
            rva=0x1000+raw-0x200
            target=0x10a0 if raw!=0x620 else 0x10a8
            d[raw:raw+2]=bytes((0xff,op))
            struct.pack_into('<i',d,raw+2,target-rva-6)
        struct.pack_into("<II",d,0x98+112+8*3,0x1300,12)
        struct.pack_into("<III",d,0x500,0x1400,0x1450,0x1500)
        _,_,m=inspect_pe(bytes(d),details=True,txaa_callsites=True,return_rvas=[0x1401])
        self.assertEqual(m["txaa_iat_slots"],[0x10a0])
        self.assertEqual([(c["encoding_rva"],c["kind"]) for c in m["txaa_iat_reference_candidates"]],[(0x1400,"call"),(0x1410,"jmp")])
        self.assertTrue(all(not c["instruction_boundary_verified"] for c in m["txaa_iat_reference_candidates"]))
        self.assertTrue(all(len(c["runtime_functions"])==1 for c in m["txaa_iat_reference_candidates"]))
        self.assertEqual(len(m["locations"][0]["runtime_functions"]),1)
        struct.pack_into('<I',d,0x98+240+36,0x40000040)
        self.assertEqual(inspect_pe(bytes(d),details=True,txaa_callsites=True)[2]["txaa_iat_reference_candidates"],[])
    def test_export_and_return_location(self):
        arch,_,meta=inspect_pe(exported_fixture(),details=True,return_rvas=[0x1401,0x1450,0x1451])
        self.assertEqual(arch,"x64")
        self.assertEqual(meta["exports"][0]["names"],[RESOLVE])
        self.assertEqual(meta["exports"][0]["kind"],"code")
        self.assertEqual(meta["exports"][0]["ordinal"],7)
        self.assertEqual([len(x["runtime_functions"]) for x in meta["locations"]],[1,1,0])
        self.assertEqual(inspect_pe(exported_fixture(True),details=True)[2]["exports"][0]["kind"],"forwarder")
        malformed=bytearray(exported_fixture());struct.pack_into('<H',malformed,0x448,1)
        with self.assertRaises(ValueError):inspect_pe(malformed,details=True)
    def test_return_section_extent_classification(self):
        d=bytearray(exported_fixture())
        section=0x98+240
        # First 0x600 bytes physically backed, with an extra virtual tail.
        struct.pack_into('<I',d,section+8,0x900)
        _,_,m=inspect_pe(bytes(d),details=True,return_rvas=[0x1401,0x1601,0x1901])
        locations=m['locations']
        self.assertEqual([x['section_classification'] for x in locations],
                         ['file_backed_executable','virtual_only','no_section'])
        self.assertEqual([x['executable'] for x in locations],[True,False,False])
        self.assertTrue(locations[1]['section_candidates'][0]['in_virtual_extent'])
        self.assertFalse(locations[1]['section_candidates'][0]['file_backed'])
        self.assertTrue(m['exception_directory']['parsed'])
        # Unwind coverage without executable bytes is only a separate lead.
        struct.pack_into('<I',d,section+36,0x40000040)
        m=inspect_pe(bytes(d),details=True,return_rvas=[0x1401])[2]
        row=m['locations'][0]
        self.assertEqual(row['section_classification'],'no_execute_flag')
        self.assertFalse(row['executable'])
        self.assertEqual(row['runtime_functions'],[])
        self.assertEqual(len(row['unwind_range_candidates_without_code_mapping']),1)
        # Raw padding is distinct from the nominal virtual extent.
        struct.pack_into('<I',d,section+8,0x400)
        row=inspect_pe(bytes(d),details=True,return_rvas=[0x1401])[2]['locations'][0]
        self.assertFalse(row['section_candidates'][0]['in_virtual_extent'])
        self.assertTrue(row['section_candidates'][0]['file_backed'])
    def test_engine_linkage_exact_pins(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder=Path(tmp)
            exe=fixture()
            dll=fixture(RESOLVE.encode(),delay=True,library=TXAA_NAME.encode())
            txaa=exported_fixture()
            for name,data in (("FarCry4.exe",exe),("FC64.dll",dll),(TXAA_NAME,txaa)):
                (folder/name).write_bytes(data)
            pins={k:hashlib.sha256(v).hexdigest() for k,v in (("farcry4.exe",exe),("fc64.dll",dll))}
            with patch("game_preflight.REQUIRED",pins),patch("game_preflight.TXAA_SHA",hashlib.sha256(txaa).hexdigest()):
                r=engine_linkage(folder)
                self.assertTrue(r["resolve_static_linkage_candidate"])
                self.assertTrue(r["resolve_named_imports"][0]["delayed"])
                self.assertFalse(r["abi_verified"])
                self.assertFalse(r["activation_allowed"])
                (folder/"FC64.dll").write_bytes(dll+b"changed")
                with self.assertRaises(ValueError):engine_linkage(folder)
    def test_txaa_stack_and_startup_correlation(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder=Path(tmp)
            exe=fixture()
            dll=fixture(RESOLVE.encode(),library=TXAA_NAME.encode())
            txaa=exported_fixture()
            for name,data in (("FarCry4.exe",exe),("FC64.dll",dll),(TXAA_NAME,txaa)):
                (folder/name).write_bytes(data)
            pins={k:hashlib.sha256(v).hexdigest() for k,v in (("farcry4.exe",exe),("fc64.dll",dll))}
            startup=folder/"startup.csv"
            startup.write_text("seq,event,pid,tid,chain_id,flags,caller_module,return_rva\n1,present_success,10,20,1,0,fc64,5121\n")
            stack=folder/"stack.csv"
            header="sample,mode,ordinal,pid,tid,depth,module,return_rva\n"
            stack.write_text(header+"1,0,500,10,20,5,txaa,5121\n1,0,500,10,20,9,fc64,5121\n")
            with patch("game_preflight.REQUIRED",pins),patch("game_preflight.TXAA_SHA",hashlib.sha256(txaa).hexdigest()):
                r=engine_linkage(folder,startup,txaa_stack_csv=stack)
                self.assertTrue(r["txaa_stack"]["same_process_logs"])
                a=r["txaa_stack"]["samples"][0]
                self.assertTrue(a["resolve_range_candidate"])
                self.assertTrue(a["fc64_frame_observed"])
                self.assertEqual(a["same_thread_startup_event_sequences"],[1])
                self.assertFalse(r["txaa_stack"]["actual_call_verified"])
                self.assertFalse(r["activation_allowed"])
                stack.write_text(header+"1,0,500,11,20,5,txaa,5121\n")
                with self.assertRaisesRegex(ValueError,"process mismatch"):engine_linkage(folder,startup,txaa_stack_csv=stack)
                stack.write_text(header)
                self.assertEqual(engine_linkage(folder,txaa_stack_csv=stack)["txaa_stack"]["sample_count"],0)
    def test_txaa_stack_rejects_inconsistent_rows(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"stack.csv"
            header="sample,mode,ordinal,pid,tid,depth,module,return_rva\n"
            for rows in ("1,12,100,10,20,1,txaa,500\n",
                         "1,0,100,10,20,24,txaa,500\n",
                         "1,0,100,10,20,0,unknown,500\n",
                         "1,0,100,10,20,2,txaa,500\n1,0,100,10,21,3,fc64,600\n",
                         "1,0,100,10,20,2,txaa,500\n2,0,100,10,20,3,fc64,600\n",
                         "1,0,100,10,20,2,txaa,500\n1,0,100,10,20,2,fc64,600\n"):
                with self.subTest(rows=rows):
                    p.write_text(header+rows)
                    with self.assertRaises(ValueError):read_txaa_stack(p)
    def test_txaa_coverage(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"coverage.csv"
            header=",".join(TXAA_COVERAGE_COLUMNS)+"\n"
            p.write_text(header)
            self.assertEqual(summarize_txaa_coverage(read_txaa_coverage(p))["findings"],["no_coverage_checkpoint"])
            first="1,10,20,0,12,1,0,100,2,100,3,100,0,0,0,0,0,0\n"
            second="30,10,20,1,20,2,0,200,4,300,6,200,2,1,0,1,0,1\n"
            p.write_text(header+first+second)
            rows=read_txaa_coverage(p)
            result=summarize_txaa_coverage(rows)
            self.assertEqual(result["checkpoint_count"],2)
            self.assertIn("context_conflict_observed",result["findings"])
            self.assertIn("matching_direct_draw_observed",result["findings"])
            self.assertIn("stack_rows_missing_or_not_supplied",result["findings"])
            self.assertFalse(result["activation_allowed"])
            self.assertIn("no_matching_bind_within_examined_budget",summarize_txaa_coverage(rows[:1])["findings"])
            with self.assertRaisesRegex(ValueError,"process mismatch"):
                summarize_txaa_coverage(rows,observations=[{"pid":11}])
            for bad in (second.replace("30,10,20","120,10,20"),
                        second.replace("30,10,20","30,11,20"),
                        second.replace(",200,2,1,0,1,",",200,2,1,1,1,"),
                        second.replace(",200,2,1,0,1,",",200,201,1,0,1,")):
                p.write_text(header+first+bad)
                with self.assertRaises(ValueError):read_txaa_coverage(p)
    def test_txaa_coverage_chain_epochs(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"coverage.csv"
            header=",".join(("chain_present",*TXAA_COVERAGE_COLUMNS[1:]))+"\n"
            first="1,10,20,0,12,1,0,100,2,100,3,100,0,0,0,0,0,0\n"
            second="1,10,20,1,20,2,0,200,4,300,6,200,2,1,0,1,0,0\n"
            p.write_text(header+first+second)
            rows=read_txaa_coverage(p)
            self.assertEqual([r["present_scope"] for r in rows],["chain_epoch","chain_epoch"])
            result=summarize_txaa_coverage(rows,observations=[{"pid":10,"event":"capture_followed"}])
            self.assertNotIn("chain_follow_not_covered_by_last_checkpoint",result["findings"])
            self.assertIn("chain_follow_not_covered_by_last_checkpoint",
                summarize_txaa_coverage(rows[:1],observations=[{"pid":10,"event":"capture_followed"}])["findings"])
            p.write_text(header+first+second.replace("1,10,20,1,","30,10,20,1,"))
            with self.assertRaises(ValueError):read_txaa_coverage(p)
    def test_txaa_views_correlate_only_descriptors(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"views.csv"
            header=",".join(TXAA_VIEW_COLUMNS)+"\n"
            row="1,10,100,20,30,1,3840,2160,2,10,3840,2160,1,34,3840,2160,1,10,3840,2160,1,10\n"
            stack=[{"sample":1,"mode":10,"ordinal":100,"pid":20,"tid":30}]
            p.write_text(header+row)
            result=summarize_txaa_views(read_txaa_views(p),stack)
            self.assertEqual(result["samples"][0]["finding"],"three_input_equal_extent_candidate")
            self.assertFalse(result["activation_allowed"])
            self.assertFalse(result["resource_identity_verified"])
            with self.assertRaises(ValueError):summarize_txaa_views(read_txaa_views(p),[{**stack[0],"ordinal":101}])
            p.write_text(header+row.replace(",3840,2160,2,10,",",3840,2160,1,10,"))
            self.assertEqual(summarize_txaa_views(read_txaa_views(p),stack)["samples"][0]["finding"],"three_input_descriptor_contract_not_met")
            p.write_text(header+row.replace(",3840,2160,2,10,",",0,2160,2,10,"))
            with self.assertRaises(ValueError):read_txaa_views(p)
            p.write_text(header+row+row)
            with self.assertRaises(ValueError):read_txaa_views(p)
            p.write_text(header)
            self.assertEqual(summarize_txaa_views(read_txaa_views(p),stack)["stack_samples_without_snapshot"],[1])
    def test_txaa_user_marker_baseline(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"coverage.csv"
            header=",".join(("gameplay_chain_present",*TXAA_COVERAGE_COLUMNS[1:]))+"\n"
            first="1,10,20,1,12,1,0,100,2,100,3,0,0,0,0,0,0,0\n"
            second="30,10,20,1,20,2,0,200,4,300,6,100,2,1,0,1,0,0\n"
            p.write_text(header+first+second)
            rows=read_txaa_coverage(p)
            result=summarize_txaa_coverage(rows)
            self.assertTrue(result["user_marker_observed"])
            self.assertEqual(result["since_marker_observed"]["selected_draws"],200)
            self.assertEqual(result["since_marker_observed"]["examined_binds"],100)
            self.assertIn("no_post_marker_checkpoint",summarize_txaa_coverage(rows[:1])["findings"])
            self.assertFalse(result["activation_allowed"])
            p.write_text(header+first.replace(",100,3,0,0,0,",",100,3,1,0,0,"))
            with self.assertRaises(ValueError):read_txaa_coverage(p)
    def test_txaa_coverage_mode_counts(self):
        from game_preflight import TXAA_MODE_DRAW_COLUMNS
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"coverage.csv"
            header=",".join(("gameplay_chain_present",*TXAA_COVERAGE_COLUMNS[1:],*TXAA_MODE_DRAW_COLUMNS))+"\n"
            first="1,10,20,1,12,1,0,100,2,100,3,0,0,0,0,0,0,0"
            second="30,10,20,1,20,2,0,200,4,300,6,100,3,3,1,1,0,0"
            def row(base,counts):return base+","+",".join(map(str,counts))+"\n"
            counts=[1]+[0]*9+[1,0]
            p.write_text(header+row(first,[0]*12)+row(second,counts))
            result=summarize_txaa_coverage(read_txaa_coverage(p))
            self.assertEqual(result["matched_draws_by_mode"],counts)
            self.assertEqual(result["matched_draws_by_input_class"]["three_input_candidates"],1)
            self.assertIn("three_input_mode_draw_observed",result["findings"])
            self.assertFalse(result["activation_allowed"])
            p.write_text(header+row(first,[0]*12)+row(second,[2]+[0]*11))
            self.assertIn("no_three_input_mode_in_recorded_matched_draws",summarize_txaa_coverage(read_txaa_coverage(p))["findings"])
            p.write_text(header+row(first,[0]*12)+row(second,[3]+[0]*11))
            with self.assertRaisesRegex(ValueError,"per-mode"):read_txaa_coverage(p)
            third=second.replace("30,10,20","120,10,20")
            p.write_text(header+row(first,[0]*12)+row(second,counts)+row(third,[2]+[0]*11))
            with self.assertRaisesRegex(ValueError,"per-mode"):read_txaa_coverage(p)
    def test_startup_csv_bounds(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"trace.csv"
            header="seq,event,pid,tid,chain_id,flags,caller_module,return_rva\n"
            p.write_text(header+"1,present_enter,1,2,1,0,fc64,5121\n")
            self.assertEqual(read_startup_rvas(p)[0]["return_rva"],5121)
            p.write_text(header+"1,present_enter,1,2,1,0,unknown,5121\n")
            with self.assertRaises(ValueError):read_startup_rvas(p)
            p.write_text("seq,event\n1,present_enter\n")
            with self.assertRaises(ValueError):read_startup_rvas(p)
    def test_live_startup_ranges(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"trace.csv"
            header="seq,event,pid,tid,chain_id,flags,caller_module,return_rva,live_begin_rva,live_end_rva\n"
            base="1,present_enter,1,2,1,0,fc64,5121,"
            p.write_text(header+base+"5000,5121\n")
            self.assertEqual(read_startup_rvas(p)[0]["live_runtime_function"],{"begin_rva":5000,"end_rva":5121})
            p.write_text(header+base+"0,0\n")
            self.assertIsNone(read_startup_rvas(p)[0]["live_runtime_function"])
            for invalid in ("5121,5200","5000,5120","0,5200","5000,4294967296"):
                p.write_text(header+base+invalid+"\n")
                with self.assertRaises(ValueError):read_startup_rvas(p)
            p.write_text(header.replace(",live_end_rva","")+base+"5000\n")
            with self.assertRaises(ValueError):read_startup_rvas(p)
    def test_native_build_pins_match(self):
        source=(Path(__file__).resolve().parent.parent/'native-runtime'/'game_build_guard.hpp').read_text(encoding='utf-8')
        self.assertIn('gameExeSha[]="'+REQUIRED['farcry4.exe']+'"',source)
        self.assertIn('gameDllSha[]="'+REQUIRED['fc64.dll']+'"',source)
    def test_normal(self):
        self.assertEqual(imports(fixture())[0]["symbols"],["D3D11CreateDevice"])
    def test_delay(self):
        self.assertTrue(imports(fixture(delay=True))[0]["delayed"])
    def test_bad(self):
        with self.assertRaises(ValueError): imports(fixture()[:0x300])
    def test_x86_normal_and_delay(self):
        for delay in (False,True):
            arch, items=inspect_pe(fixture(x86=True,delay=delay))
            self.assertEqual(arch,"x86")
            self.assertEqual(items[0]["symbols"],["D3D11CreateDevice"])
            self.assertEqual(items[0]["delayed"],delay)
    def test_mixed_architecture(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)
            original=fixture()
            (p/"FarCry4.exe").write_bytes(original)
            (p/"FC64.dll").write_bytes(original)
            (p/"Editor.dll").write_bytes(fixture(b"_CorDllMain",x86=True,library=b"mscoree.dll"))
            hashes={n:hashlib.sha256(original).hexdigest() for n in ("farcry4.exe","fc64.dll")}
            with patch("game_preflight.REQUIRED",hashes):
                x=inventory(p)
                self.assertTrue(x["static_checks_pass"])
                self.assertEqual(x["architectures"]["Editor.dll"],"x86")
                self.assertFalse(x["deployment_allowed"])
                (p/"Editor.dll").write_bytes(fixture(x86=True))
                self.assertFalse(inventory(p)["static_checks_pass"])
                (p/"Editor.dll").write_bytes(fixture(x86=True)[:0x300])
                self.assertFalse(inventory(p)["static_checks_pass"])
    def test_inventory(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)
            (p/"FC64.dll").write_bytes(fixture(b"D3D11Other"))
            (p/"d3d11.dll").write_bytes(fixture())
            x=inventory(p)
            self.assertFalse(x["static_checks_pass"])
            self.assertFalse(x["deployment_allowed"])
            self.assertEqual(x["unsupported_imports"][0]["symbol"],"D3D11Other")
            self.assertEqual(x["conflicts"],["d3d11.dll"])
if __name__=="__main__":
    unittest.main()
