import hashlib,json,tempfile,unittest
from pathlib import Path
from unittest.mock import patch
import viewmodel_game_trial as t

class TrialRecoveryTests(unittest.TestCase):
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

if __name__=='__main__':unittest.main()
