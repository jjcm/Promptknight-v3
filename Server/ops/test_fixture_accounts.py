"""No real identities, logins or remote services are used."""
import sqlite3
import unittest
from unittest import mock
import fixture_accounts as kit


class FixtureAccounts(unittest.TestCase):
    def setUp(self):
        self.db=sqlite3.connect(':memory:')
        self.addCleanup(self.db.close)
        self.db.executescript("""CREATE TABLE users(id TEXT PRIMARY KEY,username TEXT,email TEXT);
            CREATE TABLE account_kinds(uid TEXT PRIMARY KEY,kind TEXT,source TEXT,changed INTEGER);""")
        self.records=[]
        for i in range(4):
            uid,name=f'{i:032x}',f'pkqa_{i:010x}'
            mail=name+'@example.test'
            self.db.execute('INSERT INTO users VALUES (?,?,?)',(uid,name,mail))
            self.records.append(dict(id=uid,username=name,email=mail,password='discard'))

        self.db.commit()

    def test_fixture_import_is_explicit(self):
        db=self.db
        db.execute("INSERT INTO account_kinds VALUES (?,'player','admin',0)",(self.records[1]['id'],))
        db.commit()
        targets=kit.identify(self.records[:2])
        self.assertEqual(kit.reconcile(db,targets,False),dict(verified=2,added=0))
        self.assertEqual(kit.reconcile(db,targets,True),dict(verified=2,added=1))
        self.assertEqual(kit.reconcile(db,targets,True),dict(verified=2,added=0))
        self.assertEqual(list(db.execute('SELECT kind,source FROM account_kinds ORDER BY uid')),
            [('test','fixture'),('player','admin')])

    def test_mismatch_refuses_batch(self):
        for row in [dict(self.records[0],username='SomeoneElse'),dict(self.records[0],email='old@example.test')]:
            with self.assertRaises(ValueError):kit.identify([row])
        with self.assertRaises(ValueError):
            kit.reconcile(self.db,kit.identify(self.records)+['a'*64],True)
        self.assertEqual(list(self.db.execute('SELECT * FROM account_kinds')),[])

    @mock.patch('deploy.run')
    def test_sends_digests_only(self,run):
        run.return_value.stdout='{"verified":4,"added":0}'
        self.assertEqual(kit.sync(self.records)['verified'],4)
        command=run.call_args.kwargs['input']
        for row in self.records:
            for field in row.values():
                self.assertNotIn(field,command)
        self.assertIn('mode=ro',command)
