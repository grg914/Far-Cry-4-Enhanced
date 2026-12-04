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

if __name__=='__main__':unittest.main()
