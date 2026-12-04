"""Experimental offline single-player pinned FOV trials.
No DLLs, no DLSS, no menu binding. Restore original archive pair afterwards.
Requires exclusive access to the closed game and original stock pair.
"""
import argparse, hashlib, json, os, pathlib, shutil, sys, tempfile
from types import SimpleNamespace
ROOT=pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0,str(ROOT/'settings'))
import rebuild
from diagnostic_session import require_closed

NAMES=('patch_hd.fat','patch_hd.dat')
ORIGINAL={'patch_hd.fat':'b8ac46fa7c96683475a5ec44505b2a4e99ead113dc1db2a892d0994fe657ec25',
          'patch_hd.dat':'82ad7b4befae8bebb6a340d089e13bfbfc9abff070b9985aed7ecdfbe5d6800d'}
TRIAL={'patch_hd.fat':'ed015ba96b1f4aa5641e3deb959aa1988ceecd654a1f89e514221894d57890db',
       'patch_hd.dat':'ef4412ff0b5ee833fc5fcd3611030d4afc2890371f5c2a78f7f5bc93d54214b3'}
RECEIPT='.fc4-viewmodel-trial-95'
COMBINED_RECEIPT='.fc4-fov-trial-95-120-120'
COMBINED={'patch_hd.fat':'5e1200e5c3401f741853f66b5a5d620ef1d816e3d66ae7e8156ef3c2142ac8ae',
          'patch_hd.dat':'4606a93756e4ac70a43251931bb500d6c7d509b496ffc4caf4f9f53b68c9aad1'}

def trial_hashes(combined):
    return COMBINED if combined else TRIAL

def digest(path):
    if path.is_symlink() or not path.is_file():raise ValueError('Missing or linked file: '+str(path))
    return rebuild.b.sha(path)

def state(data):
    return {n:digest(data/n) for n in NAMES}

def backup_path(receipt,n):
    return receipt/(n+'.original')

def copy_verified(src,dest,wanted):
    if digest(src)!=wanted:raise ValueError('Unexpected source: '+str(src))
    with src.open('rb') as f,dest.open('xb') as out:
        shutil.copyfileobj(f,out,1024*1024)
        out.flush();os.fsync(out.fileno())
    if digest(dest)!=wanted:raise ValueError('Copy verification failed: '+str(dest))

def replace_one(data,n,src,old,new):
    # Same-directory temporary file and single-file atomic replace. The pair
    # is not atomic; the verified receipt permits recovery after interruption.
    if digest(data/n)!=old:raise ValueError('Archive changed: '+n)
    with tempfile.TemporaryDirectory(prefix='.fc4-swap-',dir=data) as tmp:
        dest=pathlib.Path(tmp)/'resource.tmp'
        copy_verified(src,dest,new)
        if digest(data/n)!=old:raise ValueError('Archive changed before replace: '+n)
        # The copy and hashes may take a long time on real archives.
        # Recheck immediately before each replacement, including recovery.
        require_closed()
        os.replace(dest,data/n)
    if digest(data/n)!=new:raise ValueError('Replacement verification failed: '+n)

def check_receipt(data,receipt,combined=False):
    trial=trial_hashes(combined)
    p=receipt/'receipt.json'
    if receipt.is_symlink() or p.is_symlink() or not p.is_file() or p.stat().st_size>16384:
        raise ValueError('Missing or invalid trial receipt')
    meta=json.loads(p.read_text(encoding='utf-8'))
    if meta!={'schema':1,'data_dir':str(data),'original':ORIGINAL,'trial':trial}:
        raise ValueError('Trial receipt identity mismatch')
    if {n:digest(backup_path(receipt,n)) for n in NAMES}!=ORIGINAL:
        raise ValueError('Original backup mismatch')

def inspect_trial(data,receipt,combined=False):
    """Read-only inspection; never repair, install or delete automatically."""
    trial=trial_hashes(combined)
    current=state(data)
    if current==ORIGINAL:
        archives='original'
    elif current==trial:
        archives='trial'
    elif all(current[n] in (ORIGINAL[n],trial[n]) for n in NAMES):
        archives='partial'
    else:
        archives='foreign'
    backup='absent'
    if receipt.exists() or receipt.is_symlink():
        try:
            check_receipt(data,receipt,combined)
            backup='verified'
        except (OSError,ValueError) as exc:
            backup='invalid'
    return {'archives':archives,'sha256':current,'backup':backup,
            'restore_possible':backup=='verified' and archives in ('trial','partial'),
            'game_effect_verified':False,'writes_performed':False}

def restore_pair(data,receipt,combined=False):
    trial=trial_hashes(combined)
    check_receipt(data,receipt,combined)
    before=state(data)
    if any(before[n] not in (ORIGINAL[n],trial[n]) for n in NAMES):
        raise ValueError('Unknown archive contents; refusing to overwrite newer or foreign files')
    for n in NAMES:
        if before[n]!=ORIGINAL[n]:
            replace_one(data,n,backup_path(receipt,n),before[n],ORIGINAL[n])
    if state(data)!=ORIGINAL:raise ValueError('Restore verification failed')
    return {'original_restored':True,'backup_retained':True}

class _RehearsalInterruption(Exception):
    """Deliberate interruption between the two archive replacements."""


def apply_pair(data,receipt,pair,combined=False,*,rehearse=False):
    trial=trial_hashes(combined)
    try:
        for index,n in enumerate(NAMES):
            replace_one(data,n,pair/n,ORIGINAL[n],trial[n])
            if rehearse and index==0:
                raise _RehearsalInterruption()
        if state(data)!=trial:raise ValueError('Trial pair verification failed')
    except BaseException as failure:
        try:
            restore_pair(data,receipt,combined)
        except Exception as exc:
            print('Automatic recovery incomplete; retain receipt:',receipt,exc,file=sys.stderr)
            raise RuntimeError('Archive recovery incomplete') from exc
        if isinstance(failure,_RehearsalInterruption):
            if state(data)!=ORIGINAL:raise ValueError('Rehearsal restoration verification failed')
            return
        raise


def install(data,receipt,ask=input,combined=False,*,rehearse_rollback=False):
    trial=trial_hashes(combined)
    if rehearse_rollback and not combined:raise ValueError('Rollback rehearsal requires combined trial')
    resources=511 if combined else 406
    if receipt.exists() or receipt.is_symlink():raise ValueError('Existing trial receipt; restore or inspect it first')
    if state(data)!=ORIGINAL:raise ValueError('Original archive pair required')
    # Stage beside the game directory, not inside it: the real rebuild
    # rejects vehicle/mount staging under the installation root. Keep the
    # same volume when possible; replace_one still stages atomic swaps
    # beside the destination only after backup and consent.
    game_root=data.resolve().parent
    stage_parent=game_root.parent
    if stage_parent.is_relative_to(game_root):
        raise ValueError('No sibling staging location outside the game folder')
    with tempfile.TemporaryDirectory(prefix='fc4-viewmodel-stage-',dir=stage_parent) as tmp:
        stage=pathlib.Path(tmp)/'staged'
        args=SimpleNamespace(base=data,graphics=None,weapons=None,blood=None,golden=None,output=stage,
                             vehicle_fov=120 if combined else None,mount_fov=120 if combined else None)
        report=rebuild.rebuild(rebuild.parse('viewmodel_fov=95'),args)
        pair=stage/'native'
        if state(pair)!=trial or report['native']['resources']!=resources:
            raise ValueError('Rebuild differs from independently validated trial pair')
        print(f'Verified {resources}-resource FOV trial; no DLSS or menu integration.')
        question=('Rehearse interrupted replacement, verify original restoration, then install experimental pair? [y/N] '
                  if rehearse_rollback else 'Install experimental archive pair for offline single-player? [y/N] ')
        if ask(question).strip().lower()!='y':
            return {'cancelled':True}
        require_closed()
        if state(data)!=ORIGINAL:raise ValueError('Original changed before backup')
        receipt.mkdir(exist_ok=False)
        for n in NAMES:copy_verified(data/n,backup_path(receipt,n),ORIGINAL[n])
        meta={'schema':1,'data_dir':str(data),'original':ORIGINAL,'trial':trial}
        with (receipt/'receipt.json').open('x',encoding='utf-8') as f:
            json.dump(meta,f,indent=2);f.flush();os.fsync(f.fileno())
        check_receipt(data,receipt,combined)
        if rehearse_rollback:
            apply_pair(data,receipt,pair,combined,rehearse=True)
            print('Rollback rehearsal: both original archive SHA256 values verified.',flush=True)
            require_closed()
            check_receipt(data,receipt,combined)
            if state(data)!=ORIGINAL:raise ValueError('Original changed after rehearsal')
        apply_pair(data,receipt,pair,combined)
    return {'installed':True,'requested_degrees':95,'vehicle_degrees':120 if combined else None,
            'mount_degrees':120 if combined else None,'rollback_rehearsal_verified':rehearse_rollback,
            'game_effect_verified':False,'backup':str(receipt)}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('action',choices=('status','install','restore'));p.add_argument('--data-dir',required=True,type=pathlib.Path)
    p.add_argument('--confirm-experimental',action='store_true')
    p.add_argument('--combined',action='store_true',help='Select pinned 95/120/120 trial for all actions')
    p.add_argument('--rehearse-rollback',action='store_true',help='Combined install: interrupt after first archive replacement, restore and verify both originals before final installation')
    a=p.parse_args()
    if a.rehearse_rollback and (a.action!='install' or not a.combined):p.error('--rehearse-rollback requires install --combined')
    if sys.platform!='win32' or (a.action!='status' and not a.confirm_experimental):p.error('Windows required; install/restore require --confirm-experimental')
    data=a.data_dir.resolve()
    if data.name.casefold()!='data_win32' or not (data.parent/'bin'/'FarCry4.exe').is_file() or not (data.parent/'bin'/'FC64.dll').is_file():
        p.error('Invalid Far Cry 4 installation')
    receipt=data.parent/(COMBINED_RECEIPT if a.combined else RECEIPT)
    if a.action=='status':
        print(json.dumps(inspect_trial(data,receipt,a.combined),indent=2))
        return
    require_closed()
    if a.action=='install':result=install(data,receipt,combined=a.combined,rehearse_rollback=a.rehearse_rollback)
    else:
        check_receipt(data,receipt,a.combined)
        if input('Restore exact original archive pair? [y/N] ').strip().lower()!='y':return
        require_closed()
        result=restore_pair(data,receipt,a.combined)
    print(json.dumps(result,indent=2))

if __name__=='__main__':main()
