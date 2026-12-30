"""Only retained drawings can supplement an existing admin review."""
import base64
from pathlib import Path
import sqlite3
import tempfile
import unittest

from admin_history import apply_sketches


class BackfillTests(unittest.TestCase):
    def test_history_cannot_edit_queue_or_replace_existing_sketch(self):
        with tempfile.TemporaryDirectory() as tmp:
            path=str(Path(tmp)/'test.sqlite')
            db=sqlite3.connect(path)
            db.executescript("""CREATE TABLE studio_inputs(skin TEXT PRIMARY KEY, sketch BLOB, sketch_sha TEXT, original TEXT);
              CREATE TABLE skins(id TEXT PRIMARY KEY,state TEXT,bundle TEXT);""")
            keys=['p'+str(n)*32 for n in range(8)]
            bundle='a'*64
            with db:
                for key,status in zip(keys,['ready','failed','refunded','queued','working','ready','canceled','ready']):
                    db.execute('INSERT INTO skins VALUES (?,?,?)',(key,status,bundle))
                db.execute('INSERT INTO studio_inputs VALUES (?,NULL,NULL,?)',(keys[0],'preserve me'))
                db.execute('INSERT INTO studio_inputs VALUES (?,?,NULL,NULL)',(keys[7],b'newer'))
            art=b'\x89PNG\r\n\x1a\nimage'
            packet=[dict(key=k,state='ready' if i in (0,5,7) else 'failed',
                         sketch=base64.b64encode(art).decode(),bundle='b'*64 if i==5 else bundle)
                    for i,k in enumerate(keys)]
            self.assertEqual(apply_sketches(packet,path),3)
            self.assertEqual(apply_sketches(packet,path),0)
            self.assertEqual(list(db.execute('SELECT sketch, original FROM studio_inputs ORDER BY skin')),
                             [(art,'preserve me'),(art,None),(art,None),(b'newer',None)])
            db.close()
