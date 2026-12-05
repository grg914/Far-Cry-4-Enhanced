"""Read-only PE32 and PE32+ compatibility inventory. Does not load or modify any DLL."""
import argparse
import csv
import hashlib
import json
import struct
import re
from pathlib import Path

MAX_FILE = 256 * 1024 * 1024
REQUIRED = {
    "farcry4.exe": "e98d3077382b42a22f80d477e454b4f757e474ca56304b2c2e3d88fe7309fa2d",
    "fc64.dll": "0c5ddf37657cd82afbb46f418616d38fea5a8014fc61c40ee18cc8c9677d44c2",
}
SUPPORTED = {"D3D11CreateDevice", "D3D11CreateDeviceAndSwapChain"}
CONFLICT = {"d3d11.dll", "dxgi.dll", "fc4enhanced.dll", "fc4d3d11bridge.dll"}

def inspect_pe(data, *, details=False, return_rvas=(), txaa_callsites=False):
    def unpack(fmt, off):
        if off < 0 or off + struct.calcsize(fmt) > len(data):
            raise ValueError("truncated PE")
        return struct.unpack_from(fmt, data, off)
    if data[:2] != b"MZ":
        raise ValueError("not MZ")
    pe, = unpack("<I", 0x3c)
    if data[pe:pe+4] != b"PE\0\0":
        raise ValueError("not PE")
    machine, sections, _, _, _, opt_size, _ = unpack("<HHIIIHH", pe+4)
    opt = pe+24
    magic, = unpack("<H", opt)
    if (machine, magic) == (0x8664, 0x20b):
        arch, dir_start, width, fmt = "x64", 112, 8, "<Q"
    elif (machine, magic) == (0x14c, 0x10b):
        arch, dir_start, width, fmt = "x86", 96, 4, "<I"
    else:
        raise ValueError("unsupported PE machine/magic")
    if not 1 <= sections <= 96 or opt_size < dir_start or opt+opt_size+40*sections > len(data):
        raise ValueError("invalid header")
    n_dirs, = unpack("<I", opt+dir_start-4)
    if n_dirs > (opt_size-dir_start)//8:
        raise ValueError("invalid directory count")
    header_size, = unpack("<I", opt+60)
    table = []
    section_meta = []
    section_extents = []
    for i in range(sections):
        virtual, va, raw_size, raw = unpack("<IIII", opt+opt_size+40*i+8)
        if raw_size and raw+raw_size > len(data):
            raise ValueError("truncated section")
        table.append((va, raw_size, raw))
        characteristics, = unpack('<I',opt+opt_size+40*i+36)
        section_meta.append((va,raw_size,characteristics))
        # PE VirtualSize describes the virtual extent; SizeOfRawData may be
        # smaller (zero-filled tail) or larger (file alignment padding).
        # Report both independently; do not infer the loaded page protection.
        if va+max(virtual,raw_size)>2**32:raise ValueError("invalid section extent")
        section_extents.append({"index":i,"rva":va,"virtual_size":virtual,
                                "raw_size":raw_size,"execute_flag":bool(characteristics&0x20000000)})
    def offset(rva, size=1):
        if rva < header_size and rva+size <= min(header_size,len(data)):
            return rva
        for va, n, raw in table:
            if va <= rva and rva+size <= va+n:
                return raw+rva-va
        raise ValueError("unmapped RVA")
    def string(rva):
        # Bound strings and require one contiguous file-backed section range.
        start = offset(rva)
        end = data.find(b"\0", start, min(len(data),start+512))
        if end < 0 or offset(rva,end-start+1) != start:
            raise ValueError("invalid string")
        return data[start:end].decode("ascii")
    def thunks(rva):
        out = []
        for i in range(65536):
            value, = unpack(fmt, offset(rva+i*width,width))
            if not value:
                return out
            if value & (1<<(width*8-1)):
                out.append("#"+str(value&0xffff))
            else:
                out.append(string(value+2))
        raise ValueError("unterminated imports")
    def directory(index):
        if n_dirs <= index:
            return 0,0
        if opt_size < dir_start+8*(index+1):
            raise ValueError("invalid directory table")
        return unpack("<II",opt+dir_start+8*index)
    result = []
    txaa_slots=set()
    for index, stride in ((1,20),(13,32)):
        base, size = directory(index)
        if not base and not size:
            continue
        if not base or size < stride or size > stride*4096:
            raise ValueError("invalid import directory")
        for i in range(size//stride):
            fields = unpack("<"+"I"*(stride//4),offset(base+i*stride,stride))
            if not any(fields):
                break
            if index == 1:
                original, _, _, name, first = fields
                lookup = original or first
            else:
                attrs,name,_,_,lookup,_,_,_ = fields
                if attrs != 1:
                    raise ValueError("unsupported delay VA mode")
            if not name or not lookup:
                raise ValueError("missing import table")
            library=string(name).lower()
            symbols=thunks(lookup)
            result.append({"library":library,"delayed":index==13,"symbols":symbols})
            if txaa_callsites and arch=="x64" and index==1 and library==TXAA_NAME:
                for j,symbol in enumerate(symbols):
                    if symbol==RESOLVE:
                        slot=first+j*width
                        if not first or slot+width>2**32:raise ValueError("invalid resolve IAT")
                        offset(slot,width)
                        txaa_slots.add(slot)
        else:
            raise ValueError("unterminated directory")
    if not details:
        return arch, result
    def executable(rva):
        return sum(1 for va,n,c in section_meta if va<=rva<va+n and c&0x20000000)==1
    # Named exports plus ordinal-only entries. Distinguish forwarders from code.
    exports=[]
    base,size=directory(0)
    if base or size:
        if not base or size<40 or base+size>2**32:
            raise ValueError("invalid export directory")
        offset(base,size)
        _,_,_,_,_,ordinal_base,nfunc,nnames,functions,names,ordinals=unpack('<IIHHIIIIIII',offset(base,40))
        if nfunc>65536 or nnames>65536 or (nnames and not nfunc):
            raise ValueError("oversized exports")
        if nfunc:
            offset(functions,4*nfunc)
        if nnames:
            offset(names,4*nnames);offset(ordinals,2*nnames)
        by_index={}
        seen=set()
        for i in range(nnames):
            name=string(unpack('<I',offset(names+4*i,4))[0])
            index,=unpack('<H',offset(ordinals+2*i,2))
            if index>=nfunc or name in seen:
                raise ValueError("invalid export name/ordinal")
            seen.add(name);by_index.setdefault(index,[]).append(name)
        for i in range(nfunc):
            rva,=unpack('<I',offset(functions+4*i,4))
            if not rva:
                if i in by_index:raise ValueError("named export has null RVA")
                continue
            forwarder=base<=rva<base+size
            target=string(rva) if forwarder else None
            if forwarder and rva+len(target)+1>base+size:
                raise ValueError("forwarder outside directory")
            exports.append({"ordinal":ordinal_base+i,"names":by_index.get(i,[]),
                            "rva":rva,"kind":"forwarder" if forwarder else "code" if executable(rva) else "other",
                            "forwarder":target})
    # x64 exception table entries identify unwind-covered function fragments.
    # Probe return_rva-1 (last byte of caller instruction), not a guessed
    # call instruction start. No disassembly or function ownership claim.
    # Exact IAT slot references, not a general instruction decoder. Search
    # executable file-backed sections for FF /2 or /4 RIP-relative encodings.
    # Embedded bytes can match; register-indirect calls, prefixes and thunks
    # can be missed. Never treat these candidates as actual instruction starts.
    candidates=[]
    if txaa_slots:
        for (va,n,raw),(_,_,characteristics) in zip(table,section_meta):
            if not characteristics&0x20000000:continue
            for match in re.finditer(rb'\xff[\x15\x25]',memoryview(data)[raw:raw+n]):
                i=match.start()
                if i+6>n:continue
                next_rva=va+i+6
                target=next_rva+unpack('<i',raw+i+2)[0]
                if target not in txaa_slots:continue
                if len(candidates)>=64:raise ValueError("too many resolve IAT references")
                candidates.append({"encoding_rva":va+i,"next_rva":next_rva,
                    "iat_rva":target,"kind":"call" if data[raw+i+1]==0x15 else "jmp",
                    "instruction_boundary_verified":False})
    queries=sorted(set(return_rvas)|{c["next_rva"] for c in candidates})
    if len(queries)>320 or any(type(q) is not int or not 0<q<2**32 for q in queries):
        raise ValueError("invalid return RVA")
    def describe_return(q):
        pc=q-1
        matched=[]
        for section in section_extents:
            rel=pc-section["rva"]
            if 0<=rel<max(section["virtual_size"],section["raw_size"]):
                matched.append({**section,"in_virtual_extent":rel<section["virtual_size"],
                                "file_backed":rel<section["raw_size"]})
        # Keep the original conservative executable test for compatibility.
        # A single virtual-only or non-executable section is not a code
        # mapping. A raw overlap is ambiguous even if one has execute set.
        if not matched:reason="no_section"
        elif len(matched)!=1:reason="ambiguous_sections"
        elif not matched[0]["file_backed"]:reason="virtual_only"
        elif not matched[0]["execute_flag"]:reason="no_execute_flag"
        else:reason="file_backed_executable"
        return {"return_rva":q,"executable":executable(pc) and reason=="file_backed_executable",
                "section_classification":reason,"section_candidates":matched,
                "runtime_functions":[],"unwind_range_candidates_without_code_mapping":[]}
    locations={q:describe_return(q) for q in queries}
    base,size=directory(3)
    exception_directory={"rva":base,"size":size,"parsed":False}
    if arch=="x64" and queries and (base or size):
        if not base or not size or size%12 or size>12*1000000:
            raise ValueError("invalid exception directory")
        start=offset(base,size)
        exception_directory['parsed']=True
        from bisect import bisect_left
        for begin,end,unwind in struct.iter_unpack('<III',memoryview(data)[start:start+size]):
            if not begin or begin>=end or not unwind:
                raise ValueError("invalid runtime function")
            # Return PCs q belong to a candidate range if begin <= q-1 < end.
            for q in queries[bisect_left(queries,begin+1):bisect_left(queries,end+1)]:
                key="runtime_functions" if locations[q]["executable"] else "unwind_range_candidates_without_code_mapping"
                ranges=locations[q][key]
                if len(ranges)>=16:raise ValueError("ambiguous runtime functions")
                ranges.append({"begin_rva":begin,"end_rva":end,"unwind_rva":unwind})
    for candidate in candidates:
        candidate["runtime_functions"]=locations[candidate["next_rva"]]["runtime_functions"]
    return arch,result,{"exports":exports,"locations":[locations[q] for q in sorted(set(return_rvas))],
        "exception_directory":exception_directory,
        "txaa_iat_slots":sorted(txaa_slots),"txaa_iat_reference_candidates":candidates}

def imports(data):
    return inspect_pe(data)[1]

def inventory(folder):
    binaries = sorted((p for p in folder.iterdir() if p.suffix.lower() in (".exe",".dll")),key=lambda p:p.name.lower())
    if len(binaries)>512:
        raise ValueError("too many binaries")
    found = {}
    architectures = {}
    errors, unsupported, conflicts, observed = [], [], [], []
    for p in binaries:
        name = p.name.lower()
        if name in found:
            errors.append({"file":p.name,"error":"ambiguous case-insensitive filename"})
            continue
        found[name] = None
        if name in CONFLICT:
            conflicts.append(p.name)
        try:
            if p.is_symlink() or not p.is_file() or p.stat().st_size > MAX_FILE:
                raise ValueError("nonregular or oversized file")
            data=p.read_bytes()
            if name in REQUIRED:
                found[name]=hashlib.sha256(data).hexdigest()
            arch, entries = inspect_pe(data)
            architectures[p.name] = arch
            if name in REQUIRED and arch != "x64":
                raise ValueError("game binary must be AMD64")
            for item in entries:
                if item["library"] == "d3d11.dll":
                    observed.append({"file":p.name,"architecture":arch,**item})
                    unsupported.extend({"file":p.name,"symbol":s,"delayed":item["delayed"]} for s in item["symbols"] if arch != "x64" or s not in SUPPORTED)
        except (OSError, ValueError, struct.error) as exc:
            errors.append({"file":p.name,"error":str(exc)})
    hashes={name:{"expected":sha,"actual":found.get(name),"matches":found.get(name)==sha} for name,sha in REQUIRED.items()}
    return {"schema":1,"files_scanned":len(binaries),"hashes":hashes,
            "architectures":architectures,"d3d11_imports":observed,"unsupported_imports":unsupported,"conflicts":conflicts,
            "parse_errors":errors,"static_checks_pass":all(x["matches"] for x in hashes.values()) and bool(observed) and not (errors or unsupported or conflicts),
            "deployment_allowed":False,"limitations":["static local imports only","dynamic loads, managed P/Invoke and loader behavior unverified","no game execution"]}

TXAA_NAME="gfsdk_txaa.win64.dll"
TXAA_SHA="6294d6526860737890b1688eeadb428af0660e256ea76978f0e26a6bed2b83ee"
RESOLVE="TxaaResolveDX"

def read_startup_rvas(path):
    """Consume only bounded current startup CSV; legacy logs yield no RVA."""
    if path.is_symlink() or not path.is_file() or path.stat().st_size>128*1024:
        raise ValueError("invalid startup CSV")
    with path.open(encoding="ascii",newline="") as file:
        raw=file.read(128*1024+1)
    if len(raw)>128*1024:raise ValueError("oversized startup CSV")
    reader=csv.DictReader(raw.splitlines())
    required={"seq","event","pid","tid","chain_id","flags","caller_module","return_rva"}
    if not required.issubset(reader.fieldnames or []):
        raise ValueError("startup CSV has no current caller provenance")
    optional={"live_begin_rva","live_end_rva"}
    present=optional.intersection(reader.fieldnames or [])
    if present and present!=optional:raise ValueError("partial live caller range columns")
    if len(set(reader.fieldnames))!=len(reader.fieldnames):raise ValueError("duplicate startup columns")
    rows=[];last=0;pid=None
    for row in reader:
        if len(rows)>=64 or None in row or any(row[k] is None for k in required):
            raise ValueError("invalid startup CSV row")
        seq,process,tid,chain,flags,rva=(int(row[k]) for k in ("seq","pid","tid","chain_id","flags","return_rva"))
        if not last<seq<=64 or not 0<process<2**32 or not 0<tid<2**32 or not 0<=chain<=16 or not 0<=flags<2**32 or not 0<=rva<2**32 or (pid is not None and process!=pid):
            raise ValueError("invalid startup identity")
        last=seq;pid=process
        module=row["caller_module"]
        if module not in ("unknown","process_exe","fc64") or (module=="unknown")!=(rva==0):
            raise ValueError("invalid caller provenance")
        record={"seq":seq,"event":row["event"],"pid":process,"tid":tid,"chain_id":chain,"flags":flags,"module":module,"return_rva":rva}
        if present:
            if any(row[k] is None for k in optional):raise ValueError("missing live caller range")
            begin,end=(int(row[k]) for k in ("live_begin_rva","live_end_rva"))
            if (begin or end) and not (module!="unknown" and 0<begin<=rva-1<end<2**32):
                raise ValueError("invalid live caller range")
            record["live_runtime_function"]={"begin_rva":begin,"end_rva":end} if begin else None
        rows.append(record)
    return rows

def read_txaa_stack(path):
    """Bounded provenance CSV, not an authenticated execution attestation."""
    path=Path(path)
    if path.is_symlink() or not path.is_file() or path.stat().st_size>128*1024:
        raise ValueError("invalid TXAA stack CSV")
    with path.open(encoding="ascii",newline="") as file:
        raw=file.read(128*1024+1)
    if len(raw)>128*1024:raise ValueError("oversized TXAA stack CSV")
    reader=csv.DictReader(raw.splitlines())
    columns=["sample","mode","ordinal","pid","tid","depth","module","return_rva"]
    if reader.fieldnames!=columns:raise ValueError("invalid TXAA stack header")
    rows=[];groups={};pid=None;last_sample=0;last_ordinal=0
    for row in reader:
        if len(rows)>=8*24 or None in row or any(row[k] is None for k in columns):
            raise ValueError("invalid TXAA stack row")
        sample,mode,ordinal,process,tid,depth,rva=(int(row[k]) for k in ("sample","mode","ordinal","pid","tid","depth","return_rva"))
        module=row["module"]
        if not (1<=sample<=8 and 0<=mode<12 and 0<ordinal<2**64 and 0<process<2**32 and 0<tid<2**32 and 0<=depth<24 and 0<=rva<2**32):
            raise ValueError("invalid TXAA stack fields")
        if module not in ("fc64","txaa","unknown") or (module=="unknown")!=(rva==0) or (module=="unknown" and depth!=0):
            raise ValueError("invalid TXAA stack module")
        if pid is not None and process!=pid:raise ValueError("mixed TXAA processes")
        pid=process
        if sample!=last_sample:
            if sample!=last_sample+1 or ordinal<=last_ordinal:
                raise ValueError("invalid TXAA sample order")
            groups[sample]=(mode,ordinal,tid)
            last_sample=sample;last_ordinal=ordinal
        elif groups[sample]!=(mode,ordinal,tid) or depth<=rows[-1]["depth"] or "unknown" in (module,rows[-1]["module"]):
            raise ValueError("inconsistent TXAA sample")
        rows.append({"sample":sample,"mode":mode,"ordinal":ordinal,"pid":process,"tid":tid,"depth":depth,"module":module,"return_rva":rva})
    return rows

TXAA_VIEW_SLOTS=("t0","t1","t2","rtv0")
TXAA_VIEW_COLUMNS=("sample","mode","ordinal","pid","tid","chain_changes")+tuple(
    slot+"_"+field for slot in TXAA_VIEW_SLOTS for field in ("width","height","samples","format"))

def read_txaa_views(path):
    """At most eight descriptor snapshots; absent and unsupported views are zeros."""
    path=Path(path)
    if path.is_symlink() or not path.is_file() or path.stat().st_size>8192:
        raise ValueError("invalid TXAA views CSV")
    with path.open(encoding="ascii",newline="") as file:raw=file.read(8193)
    if len(raw)>8192:raise ValueError("oversized TXAA views CSV")
    reader=csv.DictReader(raw.splitlines())
    if reader.fieldnames!=list(TXAA_VIEW_COLUMNS):raise ValueError("invalid TXAA views header")
    rows=[]
    for row in reader:
        if len(rows)>=8 or None in row or any(row[k] is None for k in TXAA_VIEW_COLUMNS):
            raise ValueError("invalid TXAA view row")
        r={k:int(row[k]) for k in TXAA_VIEW_COLUMNS}
        if not (1<=r["sample"]<=8 and 0<=r["mode"]<12 and 0<r["ordinal"]<2**64
                and 0<r["pid"]<2**32 and 0<r["tid"]<2**32 and 0<=r["chain_changes"]<=4):
            raise ValueError("invalid TXAA view identity")
        if rows and (r["sample"]<=rows[-1]["sample"] or r["ordinal"]<=rows[-1]["ordinal"] or
                     r["chain_changes"]<rows[-1]["chain_changes"] or
                     any(r[k]!=rows[-1][k] for k in ("pid","tid"))):
            raise ValueError("inconsistent TXAA view order")
        views={}
        for slot in TXAA_VIEW_SLOTS:
            q=[r.pop(slot+"_"+k) for k in ("width","height","samples","format")]
            if q!=[0,0,0,0] and not (0<q[0]<=16384 and 0<q[1]<=16384 and 0<q[2]<=32 and 0<q[3]<2**32):
                raise ValueError("invalid TXAA view descriptor")
            views[slot]=q
        r["views"]=views;rows.append(r)
    return rows

def summarize_txaa_views(rows,stack):
    """Correlate snapshots with captured draw stacks, not texture provenance."""
    by_sample={r["sample"]:r for r in stack}
    candidates=[]
    for row in rows:
        prior=by_sample.get(row["sample"])
        if prior is None or any(row[k]!=prior[k] for k in ("sample","mode","ordinal","pid","tid")):
            raise ValueError("TXAA view/stack identity mismatch")
        m=row["mode"];a,b,c,d=(row["views"][k] for k in TXAA_VIEW_SLOTS)
        if m<4:finding="resource_free_shader"
        elif m<8: finding="partial_input_shader"
        elif (d[2]==1 and d[0]>0 and a[2]==(4 if m%2 else 2) and
              all(q[:2]==d[:2] for q in (a,b,c)) and b[2]==c[2]==1):
            finding="three_input_equal_extent_candidate"
        else: finding="three_input_descriptor_contract_not_met"
        candidates.append({"sample":row["sample"],"mode":m,"ordinal":row["ordinal"],
                           "chain_changes":row["chain_changes"],"views":row["views"],"finding":finding})
    return {"snapshot_count":len(rows),"stack_samples_without_snapshot":sorted(set(by_sample)-{r["sample"] for r in rows}),
            "samples":candidates,"actual_access_verified":False,"resource_identity_verified":False,
            "last_writer_verified":False,"primary_chain_verified":False,"abi_verified":False,
            "activation_allowed":False,"limitations":["only PS SRV0-2 and RTV0 base 2D descriptors",
                "zero means absent or unsupported","matching descriptors do not establish texture identity or content",
                "mode roles inferred from static shader inventory, not actual access or final output",
                "no GPU completion, temporal encoding or same-frame ownership proof"]}

TXAA_COVERAGE_POINTS=(1,30,120,600,1800,3600,7200,14400)
TXAA_COVERAGE_COLUMNS=("present","pid","tid","chain_changes","shader_creations","known_txaa_creations",
    "registry_dropped","selected_binds","other_binds","selected_draws","other_draws","examined_binds",
    "matched_binds","checked_draws","mismatched_draws","stack_attempts","bind_budget_exhausted","context_conflict")

TXAA_MODE_DRAW_COLUMNS=tuple(f"mode{i}_matched_draws" for i in range(12))

def read_txaa_coverage(path):
    """Read bounded cumulative counters, never an execution attestation."""
    path=Path(path)
    if path.is_symlink() or not path.is_file() or path.stat().st_size>32768:
        raise ValueError("invalid TXAA coverage CSV")
    with path.open(encoding="ascii",newline="") as file:
        raw=file.read(32769)
    if len(raw)>32768:raise ValueError("oversized TXAA coverage CSV")
    reader=csv.DictReader(raw.splitlines())
    legacy=list(TXAA_COVERAGE_COLUMNS)
    current=["chain_present",*legacy[1:]]
    marked=["gameplay_chain_present",*legacy[1:]]
    with_modes=[*marked,*TXAA_MODE_DRAW_COLUMNS]
    if reader.fieldnames not in (legacy,current,marked,with_modes):raise ValueError("invalid TXAA coverage header")
    per_epoch=reader.fieldnames!=legacy
    marker_scoped=reader.fieldnames in (marked,with_modes)
    mode_counts=reader.fieldnames==with_modes
    columns=reader.fieldnames
    rows=[];next_point=0
    for row in reader:
        if len(rows)>=len(TXAA_COVERAGE_POINTS)*(5 if per_epoch else 1) or None in row or any(row[k] is None for k in columns):
            raise ValueError("invalid TXAA coverage row")
        r={k:int(row[k]) for k in columns}
        if per_epoch:
            r["present"]=r.pop(columns[0])
            if rows and r["chain_changes"]!=rows[-1]["chain_changes"]:next_point=0
        if (next_point>=len(TXAA_COVERAGE_POINTS) or r["present"]!=TXAA_COVERAGE_POINTS[next_point] or
            not 0<r["pid"]<2**32 or not 0<r["tid"]<2**32 or
            any(not 0<=r[k]<2**32 for k in TXAA_COVERAGE_COLUMNS[3:]) or
            r["chain_changes"]>4 or r["bind_budget_exhausted"] not in (0,1) or r["context_conflict"] not in (0,1) or
            not 0<=r["registry_dropped"]<=r["known_txaa_creations"]<=r["shader_creations"] or
            not 0<=r["matched_binds"]<=r["examined_binds"]<=min(r["selected_binds"],1000000) or
            not 0<=r["mismatched_draws"]<=r["checked_draws"]<=min(r["matched_binds"],r["selected_draws"]) or
            not 0<=r["stack_attempts"]<=min(8,r["checked_draws"]-r["mismatched_draws"]) or
            r["bind_budget_exhausted"]!=int(r["examined_binds"]==1000000)):
            raise ValueError("invalid TXAA coverage fields")
        if rows and (any(r[k]!=rows[-1][k] for k in ("pid","tid")) or
                     any(r[k]<rows[-1][k] for k in TXAA_COVERAGE_COLUMNS[3:])):
            raise ValueError("inconsistent TXAA coverage counters")
        if mode_counts:
            if (any(not 0<=r[k]<=1000000 for k in TXAA_MODE_DRAW_COLUMNS) or
                sum(r[k] for k in TXAA_MODE_DRAW_COLUMNS)!=r["checked_draws"]-r["mismatched_draws"] or
                (rows and any(r[k]<rows[-1][k] for k in TXAA_MODE_DRAW_COLUMNS))):
                raise ValueError("inconsistent TXAA per-mode draw counters")
        if marker_scoped and not rows and any(r[k] for k in ("examined_binds","matched_binds","checked_draws","mismatched_draws","stack_attempts")):
            raise ValueError("nonzero TXAA gameplay baseline")
        r["present_scope"]="user_marker_chain_epoch" if marker_scoped else "chain_epoch" if per_epoch else "session_prefix"
        rows.append(r);next_point+=1
    return rows

def summarize_txaa_coverage(rows,stack=None,observations=None):
    """Scope each discriminator to the last recorded diagnostic checkpoint."""
    stack=stack or [];observations=observations or []
    result={"checkpoint_count":len(rows),"last_checkpoint":rows[-1] if rows else None,
            "findings":[],"actual_call_verified":False,"abi_verified":False,
            "primary_chain_verified":False,"activation_allowed":False,
            "limitations":["cumulative observed hooks only; not complete renderer coverage",
                "diagnostic selected chain is not engine ownership proof",
                "counts stop at last checkpoint, and missing logs or samples are not negative proof",
                "other context counters do not identify another device or shader"]}
    if not rows:
        result["user_marker_observed"]=False
        result["findings"].append("no_coverage_checkpoint")
        return result
    r=rows[-1]; findings=result["findings"]
    marked=r.get("present_scope")=="user_marker_chain_epoch"
    result["user_marker_observed"]=marked
    if marked:
        result["marker_baseline"]=rows[0]
        result["since_marker_observed"]={k:r[k]-rows[0][k] for k in (
            "shader_creations","known_txaa_creations","selected_binds","other_binds","selected_draws","other_draws",
            "examined_binds","matched_binds","checked_draws","mismatched_draws","stack_attempts")}
        findings.append("user_marker_observed_not_gameplay_attestation")
        if len(rows)==1:findings.append("no_post_marker_checkpoint")
    else:
        findings.append("no_user_marker_scope")
    if any(x["pid"]!=r["pid"] for x in observations+stack):
        raise ValueError("TXAA coverage log process mismatch")
    if any(x["tid"]!=r["tid"] for x in stack):
        raise ValueError("TXAA stack/coverage owner mismatch")
    followed=sum(x.get("event")=="capture_followed" for x in observations)
    result["observed_chain_follow_events"]=followed
    if followed>r["chain_changes"]:
        findings.append("chain_follow_not_covered_by_last_checkpoint")
    if r["context_conflict"]:findings.append("context_conflict_observed")
    if not r["shader_creations"]:findings.append("no_selected_device_shader_creation_observed")
    elif not r["known_txaa_creations"]:findings.append("no_exact_txaa_creation_observed")
    if r["registry_dropped"]:findings.append("txaa_registry_drops_observed")
    if not r["selected_binds"]:findings.append("no_selected_context_bind_observed")
    if not r["examined_binds"]:findings.append("no_examined_bind_in_capture_scope")
    elif not r["matched_binds"]:findings.append("no_matching_bind_within_examined_budget")
    if r["matched_binds"] and not r["checked_draws"]:findings.append("no_eligible_draw_after_matching_bind")
    result["mode_counts_available"]=all(k in r for k in TXAA_MODE_DRAW_COLUMNS)
    if result["mode_counts_available"]:
        counts=[r[k] for k in TXAA_MODE_DRAW_COLUMNS]
        result["matched_draws_by_mode"]=counts
        result["matched_draws_by_input_class"]={
            "resource_free":sum(counts[:4]),"partial_inputs":sum(counts[4:8]),
            "three_input_candidates":sum(counts[8:])}
        if sum(counts[8:]):findings.append("three_input_mode_draw_observed")
        else:findings.append("no_three_input_mode_in_recorded_matched_draws")
    if r["mismatched_draws"]:findings.append("bound_shader_mismatch_observed")
    if r["checked_draws"]>r["mismatched_draws"]:findings.append("matching_direct_draw_observed")
    if r["bind_budget_exhausted"]:findings.append("bind_budget_exhausted")
    if r["stack_attempts"]:findings.append("stack_attempt_observed")
    if r["stack_attempts"]==8:findings.append("stack_budget_exhausted")
    if stack:findings.append("stack_rows_available")
    elif r["stack_attempts"]:findings.append("stack_rows_missing_or_not_supplied")
    if r["other_binds"] or r["other_draws"]:findings.append("other_context_activity_observed")
    return result

def summarize_stack(rows,locations,observations,exports):
    """Scope a return PC to one unwind range; never infer ABI/primary chain."""
    mapped={(r["module"],r["return_rva"]):r for r in locations}
    resolve=[e["rva"] for e in exports if RESOLVE in e["names"] and e["kind"]=="code"]
    samples={}
    for row in rows:
        loc=mapped.get((row["module"],row["return_rva"]),{})
        ranges=loc.get("runtime_functions",[])
        # The runtime-function range must uniquely cover the observed return
        # PC and include the export entry; this is not decoded control flow.
        contains=(row["module"]=="txaa" and loc.get("executable") is True and
                  len(ranges)==1 and len(resolve)==1 and
                  ranges[0]["begin_rva"]<=resolve[0]<ranges[0]["end_rva"])
        frame={**row,"runtime_functions":ranges,
               "section_classification":loc.get("section_classification"),
               "section_candidates":loc.get("section_candidates",[]),
               "unwind_range_candidates_without_code_mapping":loc.get("unwind_range_candidates_without_code_mapping",[]),
               "resolve_entry_in_same_unwind_range":contains}
        samples.setdefault(row["sample"],[]).append(frame)
    out=[]
    for sample,frames in samples.items():
        first=frames[0]
        # TID/PID correlation only, not proof of chain used by this draw.
        matches=[r["seq"] for r in observations if r["pid"]==first["pid"] and r["tid"]==first["tid"] and r["event"] in ("present_success","capture_selected","capture_followed")]
        out.append({"sample":sample,"mode":first["mode"],"ordinal":first["ordinal"],"pid":first["pid"],"tid":first["tid"],
                    "frames":frames,"fc64_frame_observed":any(r["module"]=="fc64" for r in frames),
                    "txaa_frame_observed":any(r["module"]=="txaa" for r in frames),
                    "resolve_range_candidate":any(r["resolve_entry_in_same_unwind_range"] for r in frames),
                    "same_thread_startup_event_sequences":matches})
    return {"samples":out,"sample_count":len(out),"same_process_logs":bool(rows and observations and rows[0]["pid"]==observations[0]["pid"]),
            "actual_call_verified":False,"abi_verified":False,"primary_chain_verified":False,"activation_allowed":False,
            "limitations":["return PCs and unwind ranges only; no decoded call or ABI","matching PID/TID is not frame, chain or ownership proof","empty or truncated trace is not proof of absence"]}

def engine_linkage(folder,startup_csv=None, *, txaa_callsites=False, txaa_stack_csv=None, txaa_coverage_csv=None):
    """Authenticate all three files; static linkage evidence, never activation."""
    folder=Path(folder)
    observations=read_startup_rvas(startup_csv) if startup_csv is not None else []
    stack=read_txaa_stack(txaa_stack_csv) if txaa_stack_csv is not None else []
    if observations and stack and observations[0]["pid"]!=stack[0]["pid"]:raise ValueError("startup/TXAA log process mismatch")
    pinned={**REQUIRED,TXAA_NAME:TXAA_SHA}
    modules={"farcry4.exe":"process_exe","fc64.dll":"fc64",TXAA_NAME:"txaa"}
    stack_locations=[]
    result={"schema":1,"hashes":{},"imports":{},"txaa_exports":[],"caller_locations":[]}
    for name,expected in pinned.items():
        matches=[p for p in folder.iterdir() if p.name.lower()==name]
        if len(matches)!=1:raise ValueError("missing or ambiguous "+name)
        path=matches[0]
        if path.is_symlink() or not path.is_file() or not 0<path.stat().st_size<=MAX_FILE:
            raise ValueError("invalid "+name)
        with path.open("rb") as file:data=file.read(MAX_FILE+1)
        actual=hashlib.sha256(data).hexdigest()
        if len(data)>MAX_FILE or actual!=expected:raise ValueError("SHA256 mismatch: "+name)
        result["hashes"][name]=actual
        queries=[r["return_rva"] for r in observations+stack if r["module"]==modules[name]]
        arch,entries,metadata=inspect_pe(data,details=True,return_rvas=queries,txaa_callsites=txaa_callsites and name=="fc64.dll")
        if txaa_callsites and name=="fc64.dll":
            result["txaa_iat_slots"]=metadata["txaa_iat_slots"]
            result["txaa_iat_reference_candidates"]=metadata["txaa_iat_reference_candidates"]
        if arch!="x64":raise ValueError("expected AMD64 "+name)
        result["imports"][name]=[e for e in entries if e["library"] in (TXAA_NAME,"d3d11.dll","dxgi.dll")]
        if name==TXAA_NAME:result["txaa_exports"]=metadata["exports"]
        for loc in metadata["locations"]:
            events=[r for r in observations if r["module"]==modules[name] and r["return_rva"]==loc["return_rva"]]
            if events:result["caller_locations"].append({"module":modules[name],**loc,
                "exception_directory":metadata["exception_directory"],"events":events})
            if any(r["module"]==modules[name] and r["return_rva"]==loc["return_rva"] for r in stack):
                stack_locations.append({"module":modules[name],**loc})
    if txaa_stack_csv is not None:
        result["txaa_stack"]=summarize_stack(stack,stack_locations,observations,result["txaa_exports"])
    if txaa_coverage_csv is not None:
        result["txaa_coverage"]=summarize_txaa_coverage(read_txaa_coverage(txaa_coverage_csv),stack,observations)
    result.update(resolve_linkage(result))
    return result

def resolve_linkage(result):
    """Recompute static name/ordinal matches from exact-build report fields."""
    modules=("farcry4.exe","fc64.dll")
    named=[e for e in result["txaa_exports"] if RESOLVE in e["names"]]
    imported=[{"module":name,"delayed":e["delayed"]} for name in modules for e in result["imports"][name] if e["library"]==TXAA_NAME and RESOLVE in e["symbols"]]
    ordinal_links=[{"module":name,"delayed":e["delayed"],"ordinal":x["ordinal"]} for name in modules for e in result["imports"][name] for x in named if e["library"]==TXAA_NAME and "#"+str(x["ordinal"]) in e["symbols"]]
    return dict(resolve_symbol=RESOLVE,resolve_named_exports=named,resolve_named_imports=imported,resolve_ordinal_imports=ordinal_links,
        resolve_static_linkage_candidate=any(e["kind"]=="code" for e in named) and bool(imported or ordinal_links),
        actual_call_verified=False,abi_verified=False,primary_chain_verified=False,activation_allowed=False,
        limitations=["static exact disk images only","RVA and unwind range are not instruction or ownership proof","dynamic loads and actual TXAA ABI/calls not verified"])

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("bin",type=Path)
    p.add_argument("--engine-linkage",action="store_true",help="authenticate three exact binaries, inspect TXAA linkage")
    p.add_argument("--startup-csv",type=Path,help="optional current caller-provenance log")
    p.add_argument("--txaa-callsites",action="store_true",help="locate candidate RIP-relative FC64 references to normal TXAA IAT")
    p.add_argument("--txaa-stack-csv",type=Path,help="optional bounded TXAA call-stack provenance log")
    p.add_argument("--txaa-coverage-csv",type=Path,help="optional bounded TXAA coverage checkpoints")
    args=p.parse_args()
    if (args.startup_csv or args.txaa_callsites or args.txaa_stack_csv or args.txaa_coverage_csv) and not args.engine_linkage:p.error("options require --engine-linkage")
    print(json.dumps(engine_linkage(args.bin,args.startup_csv,txaa_callsites=args.txaa_callsites,txaa_stack_csv=args.txaa_stack_csv,txaa_coverage_csv=args.txaa_coverage_csv) if args.engine_linkage else inventory(args.bin),indent=2))
if __name__=="__main__":
    main()
