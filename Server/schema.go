package main

const schema = `
CREATE TABLE IF NOT EXISTS users(
 id TEXT PRIMARY KEY, username TEXT NOT NULL COLLATE NOCASE UNIQUE,
 email TEXT NOT NULL COLLATE NOCASE UNIQUE, password BLOB NOT NULL, salt BLOB NOT NULL, created INTEGER NOT NULL);
CREATE TABLE IF NOT EXISTS sessions(
 hash TEXT PRIMARY KEY, uid TEXT REFERENCES users(id) ON DELETE CASCADE, expires INTEGER NOT NULL, kind TEXT NOT NULL);
CREATE INDEX IF NOT EXISTS expires ON sessions(expires);
CREATE TABLE IF NOT EXISTS pairing(
 code TEXT PRIMARY KEY, secret TEXT UNIQUE NOT NULL, user TEXT REFERENCES users(id) ON DELETE CASCADE,
 expires INTEGER NOT NULL);
CREATE TABLE IF NOT EXISTS friends(
 a TEXT REFERENCES users(id) ON DELETE CASCADE,b TEXT REFERENCES users(id) ON DELETE CASCADE,
 sender TEXT NOT NULL, accepted INTEGER NOT NULL DEFAULT 0, PRIMARY KEY(a,b), CHECK(a<b));
CREATE INDEX IF NOT EXISTS friends2 ON friends(b);
CREATE TABLE IF NOT EXISTS rounds(
 match TEXT NOT NULL, uid TEXT REFERENCES users(id) ON DELETE CASCADE, mode TEXT NOT NULL,
 rank INTEGER NOT NULL, eliminations INTEGER NOT NULL, played INTEGER NOT NULL, skin TEXT NOT NULL,
 PRIMARY KEY(match,uid));
CREATE INDEX IF NOT EXISTS history ON rounds(uid,played);
CREATE INDEX IF NOT EXISTS skin_record ON rounds(skin,uid,rank);
CREATE TABLE IF NOT EXISTS rematches(
 uid TEXT NOT NULL REFERENCES users(id) ON DELETE CASCADE,
 loss TEXT NOT NULL, skin TEXT NOT NULL, earned TEXT NOT NULL,
 spent INTEGER NOT NULL DEFAULT 0,
 PRIMARY KEY(uid,loss), UNIQUE(uid,earned));
CREATE INDEX IF NOT EXISTS next_rematch ON rematches(uid,spent);
CREATE INDEX IF NOT EXISTS wardrobe ON rounds(uid,skin,rank);
CREATE TABLE IF NOT EXISTS draws(
 uid TEXT PRIMARY KEY REFERENCES users(id) ON DELETE CASCADE,
 skin TEXT NOT NULL DEFAULT '', previous TEXT NOT NULL DEFAULT '');
CREATE TABLE IF NOT EXISTS skins(
 seq INTEGER PRIMARY KEY AUTOINCREMENT, id TEXT UNIQUE NOT NULL, uid TEXT REFERENCES users(id) ON DELETE CASCADE,
 prompt TEXT NOT NULL, rig TEXT NOT NULL, lane TEXT NOT NULL CHECK(lane IN ('free','rapid')),
 state TEXT NOT NULL CHECK(state IN ('checkout','queued','working','ready','failed','canceled','refunded')),
 reference BLOB, created INTEGER NOT NULL, queued INTEGER NOT NULL DEFAULT 0,
 began INTEGER NOT NULL DEFAULT 0, finished INTEGER NOT NULL DEFAULT 0,
 lease TEXT NOT NULL DEFAULT '', expires INTEGER NOT NULL DEFAULT 0, attempts INTEGER NOT NULL DEFAULT 0,
 label TEXT NOT NULL DEFAULT '', progress REAL NOT NULL DEFAULT 0, remaining INTEGER NOT NULL DEFAULT 0,
 touched INTEGER NOT NULL DEFAULT 0, title TEXT NOT NULL DEFAULT '', bundle TEXT NOT NULL DEFAULT '', portrait TEXT NOT NULL DEFAULT '',
 payment TEXT NOT NULL DEFAULT '', checkout TEXT NOT NULL DEFAULT '', amount INTEGER NOT NULL DEFAULT 0,
 price TEXT NOT NULL DEFAULT '',refund TEXT NOT NULL DEFAULT '',
 ownership TEXT NOT NULL DEFAULT 'trial');
-- One priority trial for an existing Blender outfit. This does not copy
-- the private source, create a fake match or displace an earned rematch.
CREATE TABLE IF NOT EXISTS featured_trials(
 uid TEXT PRIMARY KEY REFERENCES users(id) ON DELETE CASCADE,
 skin TEXT NOT NULL REFERENCES skins(id) ON DELETE CASCADE);
CREATE TABLE IF NOT EXISTS previews(
 skin TEXT PRIMARY KEY REFERENCES skins(id) ON DELETE CASCADE, step TEXT NOT NULL DEFAULT '',
 art TEXT NOT NULL DEFAULT '', digest TEXT NOT NULL DEFAULT '', thumb BLOB);
-- Keep a generated thumbnail and a small, allowlisted progress report.
-- This is separate from the transient, owner-visible preview and uploads.
CREATE TABLE IF NOT EXISTS studio_reports(
 skin TEXT PRIMARY KEY REFERENCES skins(id) ON DELETE CASCADE,
 report TEXT NOT NULL DEFAULT '{}', step TEXT NOT NULL DEFAULT '',
 art TEXT NOT NULL DEFAULT '',thumb BLOB, reel BLOB, clip TEXT NOT NULL DEFAULT '');
CREATE TRIGGER IF NOT EXISTS keep_failed_art BEFORE UPDATE OF state ON skins
 WHEN NEW.state='failed' AND OLD.state='working'
 BEGIN
 INSERT INTO studio_reports(skin,step,art,thumb)
 SELECT skin,step,art,thumb FROM previews WHERE skin=NEW.id
 ON CONFLICT(skin) DO UPDATE SET step=excluded.step,art=excluded.art,thumb=excluded.thumb;
 END;
-- Snapshot only the small, allowlisted diagnostic report on the first
-- operator retry. The normal progress cleanup below still removes the media.
CREATE TABLE IF NOT EXISTS studio_retries(
 skin TEXT PRIMARY KEY REFERENCES skins(id) ON DELETE CASCADE,
 initial TEXT NOT NULL DEFAULT '{}');
CREATE TRIGGER IF NOT EXISTS keep_first_failure BEFORE UPDATE OF state ON skins
 WHEN OLD.state IN ('failed','refunded') AND NEW.state='queued'
 BEGIN
 INSERT INTO studio_retries(skin,initial)
 VALUES(OLD.id,coalesce((SELECT report FROM studio_reports WHERE skin=OLD.id),'{}'))
 ON CONFLICT(skin) DO NOTHING;
 END;
CREATE TRIGGER IF NOT EXISTS drop_abandoned_report AFTER UPDATE OF state ON skins
 WHEN NEW.state='canceled' OR (OLD.state IN ('failed','refunded') AND NEW.state='queued')
 BEGIN DELETE FROM studio_reports WHERE skin=NEW.id; END;
CREATE TRIGGER IF NOT EXISTS finish_preview AFTER UPDATE OF state ON skins
 WHEN NEW.state NOT IN ('working','queued')
 BEGIN DELETE FROM previews WHERE skin=NEW.id; END;
CREATE INDEX IF NOT EXISTS queue ON skins(lane,state,queued,seq);
CREATE INDEX IF NOT EXISTS owner ON skins(uid,seq);
CREATE UNIQUE INDEX IF NOT EXISTS active ON skins(uid) WHERE state IN ('checkout','queued','working');
CREATE TABLE IF NOT EXISTS workers(lane TEXT PRIMARY KEY, seen INTEGER NOT NULL);
CREATE TABLE IF NOT EXISTS receipts(event TEXT PRIMARY KEY, seen INTEGER NOT NULL);
CREATE UNIQUE INDEX IF NOT EXISTS stripe_session ON skins(checkout) WHERE checkout!='';
CREATE UNIQUE INDEX IF NOT EXISTS stripe_payment ON skins(payment) WHERE payment!='';
`

// Liveness and generation validity are independent. Requeue without
// losing FIFO order, inputs, payment or partial work. The old hash permits
// a cancellation acknowledgement but no writes to an expired reservation.
const requeueLapsed = `UPDATE skins SET state='queued',expires=0,label='Resuming your character'
    WHERE state='working' AND expires<=?`

func (s *server) cleanup() {
	n := s.sec()
	for _, query := range []string{
		"DELETE FROM sessions WHERE expires<=?",
		"DELETE FROM pairing WHERE expires<=?",
		requeueLapsed,
	} {
		if _, e := s.db.Exec(query, n); e != nil {
			return
		}
	}
}
