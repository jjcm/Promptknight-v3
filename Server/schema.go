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
CREATE INDEX IF NOT EXISTS played_rounds ON rounds(played);
CREATE TABLE IF NOT EXISTS weapon_samples(
 match TEXT NOT NULL, uid TEXT NOT NULL, build TEXT NOT NULL, bots INTEGER NOT NULL DEFAULT 0,
 PRIMARY KEY(match,uid), FOREIGN KEY(match,uid) REFERENCES rounds(match,uid) ON DELETE CASCADE) WITHOUT ROWID;
CREATE UNIQUE INDEX IF NOT EXISTS bot_sample ON weapon_samples(match) WHERE bots>0;
CREATE TABLE IF NOT EXISTS weapon_usage(
 match TEXT NOT NULL, uid TEXT NOT NULL, bot INTEGER NOT NULL, slot INTEGER NOT NULL,
 shots INTEGER NOT NULL, hits INTEGER NOT NULL, damage INTEGER NOT NULL, knocks INTEGER NOT NULL,
 elims INTEGER NOT NULL, vs_players INTEGER NOT NULL,
 PRIMARY KEY(match,uid,bot,slot),
 FOREIGN KEY(match,uid) REFERENCES weapon_samples(match,uid) ON DELETE CASCADE) WITHOUT ROWID;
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
-- Legacy publications were strict passes. The worker commits a grade once,
-- along with its ready transition. Old installs need no table rewrite.
CREATE TABLE IF NOT EXISTS skin_grades(
 skin TEXT PRIMARY KEY REFERENCES skins(id) ON DELETE CASCADE,
 grade TEXT NOT NULL CHECK(grade IN ('normal','imperfect')), animations TEXT NOT NULL,
 CHECK((grade='normal' AND animations='') OR (grade='imperfect' AND length(animations) BETWEEN 1 AND 63)));
CREATE TRIGGER IF NOT EXISTS private_imperfect BEFORE UPDATE OF ownership ON skins
 WHEN NEW.ownership='blended' AND EXISTS(SELECT 1 FROM skin_grades WHERE skin=NEW.id AND grade='imperfect')
 BEGIN SELECT RAISE(ABORT,'Imperfect trial cannot enter the Blender'); END;
CREATE TABLE IF NOT EXISTS retired_media(
 kind TEXT NOT NULL CHECK(kind IN ('skin','portrait')), digest TEXT NOT NULL CHECK(length(digest)=64),
 attempts INTEGER NOT NULL DEFAULT 0, PRIMARY KEY(kind,digest));
-- Reporting only. Neither a purchase nor an administrator's gameplay or
-- billing privileges can change an account's classification. Explicit
-- player overrides survive future fixture imports.
CREATE TABLE IF NOT EXISTS account_kinds(
 uid TEXT PRIMARY KEY REFERENCES users(id) ON DELETE CASCADE,
 kind TEXT NOT NULL CHECK(kind IN ('player','test')),
 source TEXT NOT NULL CHECK(source IN ('admin','fixture')),
 changed INTEGER NOT NULL);
CREATE VIEW IF NOT EXISTS admin_players AS
 SELECT id, username, created FROM users u
 WHERE NOT EXISTS(SELECT 1 FROM account_kinds a WHERE a.uid=u.id AND a.kind='test');
CREATE VIEW IF NOT EXISTS admin_skins AS
 SELECT k.* FROM skins k
 WHERE NOT EXISTS(SELECT 1 FROM account_kinds a WHERE a.uid=k.uid AND a.kind='test');
-- One priority trial for an existing Blender outfit. This does not copy
-- the private source, create a fake match or displace an earned rematch.
CREATE TABLE IF NOT EXISTS featured_trials(
 uid TEXT PRIMARY KEY REFERENCES users(id) ON DELETE CASCADE,
 skin TEXT NOT NULL REFERENCES skins(id) ON DELETE CASCADE);
CREATE TABLE IF NOT EXISTS previews(
 skin TEXT PRIMARY KEY REFERENCES skins(id) ON DELETE CASCADE, step TEXT NOT NULL DEFAULT '',
 art TEXT NOT NULL DEFAULT '', digest TEXT NOT NULL DEFAULT '', thumb BLOB);
-- Only the browser admin can read the comparison. Preserve the chosen
-- sketch when the worker swaps preview.png for the first 3D portrait.
CREATE TABLE IF NOT EXISTS studio_inputs(
 skin TEXT PRIMARY KEY REFERENCES skins(id) ON DELETE CASCADE,
 original TEXT, has_reference INTEGER, photo BLOB, sketch BLOB, sketch_sha TEXT,
 earlier BLOB, earlier_sha TEXT);
CREATE TRIGGER IF NOT EXISTS studio_new_sketch AFTER INSERT ON previews
 WHEN NEW.art='concept' AND length(NEW.thumb)>0
 BEGIN
 INSERT INTO studio_inputs(skin,sketch,sketch_sha) VALUES(NEW.skin,NEW.thumb,NEW.digest)
 ON CONFLICT(skin) DO UPDATE SET sketch=excluded.sketch,sketch_sha=excluded.sketch_sha;
 END;
CREATE TRIGGER IF NOT EXISTS studio_changed_sketch AFTER UPDATE OF art,thumb ON previews
 WHEN NEW.art='concept' AND length(NEW.thumb)>0
 BEGIN
 INSERT INTO studio_inputs(skin,sketch,sketch_sha) VALUES(NEW.skin,NEW.thumb,NEW.digest)
 ON CONFLICT(skin) DO UPDATE SET sketch=excluded.sketch,sketch_sha=excluded.sketch_sha;
 END;
CREATE TRIGGER IF NOT EXISTS studio_earlier_sketch BEFORE UPDATE OF state ON skins
 WHEN OLD.state IN ('failed','refunded') AND NEW.state='queued'
 BEGIN
 UPDATE studio_inputs SET earlier=coalesce(earlier,sketch),
 earlier_sha=coalesce(earlier_sha,sketch_sha), sketch=NULL, sketch_sha=NULL
 WHERE skin=NEW.id;
 END;
CREATE TRIGGER IF NOT EXISTS studio_drop_canceled AFTER UPDATE OF state ON skins
 WHEN NEW.state='canceled' OR (OLD.state='checkout' AND NEW.state='failed')
 BEGIN DELETE FROM studio_inputs WHERE skin=NEW.id; END;
-- The original worker JPEG is discarded on settlement. Bound even the
-- private, resized photo comparisons by the last three results in each
-- history, including text-only jobs in those counts. A refund stays in
-- the failure history.
CREATE TRIGGER IF NOT EXISTS studio_trim_inputs AFTER UPDATE OF state ON skins
 WHEN NEW.state IN ('ready','failed','refunded') AND NEW.state<>OLD.state
 BEGIN
 UPDATE studio_inputs SET photo=NULL WHERE photo IS NOT NULL
 AND skin IN (SELECT id FROM skins WHERE state IN ('ready','failed','refunded'))
 AND skin NOT IN (SELECT id FROM skins WHERE state='ready' ORDER BY finished DESC,seq DESC LIMIT 3)
 AND skin NOT IN (SELECT id FROM skins WHERE state IN ('failed','refunded') ORDER BY finished DESC,seq DESC LIMIT 3);
 END;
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
