import hashlib,json,tempfile,unittest
from pathlib import Path
from unittest.mock import patch
import viewmodel_game_trial as t

class TrialRecoveryTests(unittest.TestCase):
    def setUp(self):
        # These fixtures use synthetic files on both Linux and Windows.
        self.closed=patch.object(t,'require_closed')
        self.check_closed=self.closed.start()
        self.addCleanup(self.closed.stop)

    def test_replace_refuses_if_game_started_during_copy(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);data=root/'data_win32';data.mkdir()
            n=t.NAMES[0];target=data/n;target.write_bytes(b'original')
            source=root/'trial';source.write_bytes(b'trial')
            self.check_closed.side_effect=ValueError('close Far Cry 4')
            with self.assertRaisesRegex(ValueError,'close Far Cry 4'):
                t.replace_one(data,n,source,t.digest(target),t.digest(source))
            self.assertEqual(target.read_bytes(),b'original')
            self.assertEqual(list(data.iterdir()),[target])

    def test_recover_partial_and_refuse_foreign(self):
        sha=lambda x:hashlib.sha256(x).hexdigest()
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);data=root/'data_win32';data.mkdir();receipt=root/'receipt';receipt.mkdir()
            old={n:sha(('old'+n).encode()) for n in t.NAMES}
            new={n:sha(('new'+n).encode()) for n in t.NAMES}
            for n in t.NAMES:
                (data/n).write_bytes(('old'+n).encode())
                t.backup_path(receipt,n).write_bytes(('old'+n).encode())
            (receipt/'receipt.json').write_text(json.dumps({'schema':1,'data_dir':str(data),'original':old,'trial':new}))
            with patch.object(t,'ORIGINAL',old),patch.object(t,'TRIAL',new):
                first=t.NAMES[0]
                (data/first).write_bytes(('new'+first).encode())
                self.assertTrue(t.restore_pair(data,receipt)['original_restored'])
                self.assertEqual(t.state(data),old)
                (data/first).write_bytes(b'foreign')
                with self.assertRaisesRegex(ValueError,'Unknown archive'):
                    t.restore_pair(data,receipt)
                self.assertEqual((data/first).read_bytes(),b'foreign')
                self.assertTrue(t.backup_path(receipt,first).exists())

    def test_status_is_read_only_and_distinguishes_recovery(self):
        sha=lambda x:hashlib.sha256(x).hexdigest()
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);data=root/'data_win32';data.mkdir();receipt=root/'receipt'
            old={n:sha(('old'+n).encode()) for n in t.NAMES}
            new={n:sha(('new'+n).encode()) for n in t.NAMES}
            for n in t.NAMES:
                (data/n).write_bytes(('old'+n).encode())
            with patch.object(t,'ORIGINAL',old),patch.object(t,'TRIAL',new):
                self.assertEqual(t.inspect_trial(data,receipt)['backup'],'absent')
                self.assertFalse(receipt.exists())
                receipt.mkdir()
                for n in t.NAMES:
                    t.backup_path(receipt,n).write_bytes(('old'+n).encode())
                meta=receipt/'receipt.json'
                meta.write_text(json.dumps({'schema':1,'data_dir':str(data),'original':old,'trial':new}))
                self.assertEqual(t.inspect_trial(data,receipt)['archives'],'original')
                first=t.NAMES[0]
                (data/first).write_bytes(('new'+first).encode())
                before={p:p.read_bytes() for p in root.rglob('*') if p.is_file()}
                result=t.inspect_trial(data,receipt)
                self.assertEqual(result['archives'],'partial')
                self.assertEqual(result['backup'],'verified')
                self.assertTrue(result['restore_possible'])
                self.assertFalse(result['writes_performed'])
                self.assertEqual(before,{p:p.read_bytes() for p in root.rglob('*') if p.is_file()})
                for n in t.NAMES:
                    (data/n).write_bytes(('new'+n).encode())
                self.assertEqual(t.inspect_trial(data,receipt)['archives'],'trial')
                (data/first).write_bytes(b'foreign')
                self.assertFalse(t.inspect_trial(data,receipt)['restore_possible'])
                self.assertEqual(t.inspect_trial(data,receipt)['archives'],'foreign')
                meta.write_text('{invalid')
                self.assertEqual(t.inspect_trial(data,receipt)['backup'],'invalid')
                self.assertEqual((data/first).read_bytes(),b'foreign')


    def test_combined_staging_passes_real_rebuild_path_guard(self):
        # Exercise the actual settings.rebuild.rebuild entrypoint. Mock only
        # native resource generation: the real archives are private.
        sha=lambda x:hashlib.sha256(x).hexdigest()
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp).resolve();game=root/'Far Cry 4';data=game/'data_win32'
            data.mkdir(parents=True);receipt=game/t.COMBINED_RECEIPT
            old={n:sha(('old'+n).encode()) for n in t.NAMES}
            new={n:sha(('new'+n).encode()) for n in t.NAMES}
            for n in t.NAMES:(data/n).write_bytes(('old'+n).encode())
            def native(base,graphics,weapons,out,**opts):
                self.assertEqual(base,data)
                self.assertFalse(out.resolve().is_relative_to(game))
                self.assertEqual(opts['vehicle_levels'],{'vehicle':120,'mount':120})
                self.assertEqual(len(opts['viewmodel_targets']),240)
                out.mkdir()
                for n in t.NAMES:(out/n).write_bytes(('new'+n).encode())
                return {'resources':511,'viewmodel':{'staged':True}}
            with patch.object(t,'ORIGINAL',old),patch.object(t,'COMBINED',new),patch.object(t.rebuild.b,'native',side_effect=native) as build:
                result=t.install(data,receipt,ask=lambda _: 'n',combined=True,rehearse_rollback=True)
                self.assertEqual(result,{'cancelled':True})
                build.assert_called_once()
                self.assertEqual(t.state(data),old)
                self.assertFalse(receipt.exists())
                self.assertEqual(list(root.iterdir()),[game])

    def test_combined_install_failure_after_first_replace(self):
        sha=lambda x:hashlib.sha256(x).hexdigest()
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);data=root/'data_win32';data.mkdir()
            receipt=root/t.COMBINED_RECEIPT
            old={n:sha(('old'+n).encode()) for n in t.NAMES}
            new={n:sha(('new'+n).encode()) for n in t.NAMES}
            for n in t.NAMES:
                (data/n).write_bytes(('old'+n).encode())
            def build(settings,args):
                self.assertEqual((args.vehicle_fov,args.mount_fov),(120,120))
                pair=args.output/'native';pair.mkdir(parents=True)
                for n in t.NAMES:(pair/n).write_bytes(('new'+n).encode())
                return {'native':{'resources':511}}
            real_replace=t.replace_one
            def fail_second(data_dir,n,src,old_hash,new_hash):
                if n==t.NAMES[1] and new_hash==new[n]:
                    self.assertEqual(t.digest(data_dir/t.NAMES[0]),new[t.NAMES[0]])
                    raise OSError('simulated second replacement failure')
                return real_replace(data_dir,n,src,old_hash,new_hash)
            with patch.object(t,'ORIGINAL',old),patch.object(t,'COMBINED',new),patch.object(t.rebuild,'rebuild',side_effect=build),patch.object(t,'require_closed'),patch.object(t,'replace_one',side_effect=fail_second):
                with self.assertRaisesRegex(OSError,'simulated second'):
                    t.install(data,receipt,ask=lambda _: 'y',combined=True)
                self.assertEqual(t.state(data),old)
                self.assertEqual(t.inspect_trial(data,receipt,True)['backup'],'verified')
                self.assertEqual(t.inspect_trial(data,receipt)['backup'],'invalid')
                self.assertFalse(t.inspect_trial(data,receipt,True)['game_effect_verified'])
                # Simulate a hard interruption without Python recovery.
                (data/t.NAMES[0]).write_bytes(('new'+t.NAMES[0]).encode())
                self.assertTrue(t.inspect_trial(data,receipt,True)['restore_possible'])
                self.assertTrue(t.restore_pair(data,receipt,True)['original_restored'])
                self.assertEqual(t.state(data),old)

    def test_combined_rollback_rehearsal_before_final_install(self):
        sha=lambda x:hashlib.sha256(x).hexdigest()
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);data=root/'data_win32';data.mkdir()
            receipt=root/t.COMBINED_RECEIPT
            old={n:sha(('old'+n).encode()) for n in t.NAMES}
            new={n:sha(('new'+n).encode()) for n in t.NAMES}
            for n in t.NAMES:(data/n).write_bytes(('old'+n).encode())
            def build(settings,args):
                pair=args.output/'native';pair.mkdir(parents=True)
                for n in t.NAMES:(pair/n).write_bytes(('new'+n).encode())
                return {'native':{'resources':511}}
            real_replace=t.replace_one
            transitions=[]
            def track(data_dir,n,src,old_hash,new_hash):
                real_replace(data_dir,n,src,old_hash,new_hash)
                transitions.append((n,t.state(data_dir)))
            with patch.object(t,'ORIGINAL',old),patch.object(t,'COMBINED',new),patch.object(t.rebuild,'rebuild',side_effect=build),patch.object(t,'require_closed'),patch.object(t,'replace_one',side_effect=track):
                result=t.install(data,receipt,ask=lambda _: 'y',combined=True,rehearse_rollback=True)
                self.assertEqual([n for n,_ in transitions],[t.NAMES[0],t.NAMES[0],*t.NAMES])
                self.assertEqual(transitions[1][1],old)
                self.assertEqual(t.state(data),new)
                self.assertTrue(result['rollback_rehearsal_verified'])
                self.assertFalse(result['game_effect_verified'])
                self.assertTrue(t.restore_pair(data,receipt,True)['original_restored'])
                self.assertEqual(t.state(data),old)

    def test_rehearsal_recovery_failure_stops_install(self):
        sha=lambda x:hashlib.sha256(x).hexdigest()
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);data=root/'data_win32';data.mkdir()
            receipt=root/t.COMBINED_RECEIPT
            old={n:sha(('old'+n).encode()) for n in t.NAMES}
            new={n:sha(('new'+n).encode()) for n in t.NAMES}
            for n in t.NAMES:(data/n).write_bytes(('old'+n).encode())
            def build(settings,args):
                pair=args.output/'native';pair.mkdir(parents=True)
                for n in t.NAMES:(pair/n).write_bytes(('new'+n).encode())
                return {'native':{'resources':511}}
            with patch.object(t,'ORIGINAL',old),patch.object(t,'COMBINED',new),patch.object(t.rebuild,'rebuild',side_effect=build),patch.object(t,'require_closed'),patch.object(t,'restore_pair',side_effect=OSError('recovery failure')):
                with self.assertRaisesRegex(RuntimeError,'recovery incomplete'):
                    t.install(data,receipt,ask=lambda _: 'y',combined=True,rehearse_rollback=True)
                self.assertEqual(t.state(data),{t.NAMES[0]:new[t.NAMES[0]],t.NAMES[1]:old[t.NAMES[1]]})
                self.assertEqual(t.inspect_trial(data,receipt,True)['backup'],'verified')
            with patch.object(t,'ORIGINAL',old),patch.object(t,'COMBINED',new):
                self.assertTrue(t.restore_pair(data,receipt,True)['original_restored'])
                self.assertEqual(t.state(data),old)

if __name__=='__main__':unittest.main()
