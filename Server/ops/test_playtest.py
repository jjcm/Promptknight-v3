"""Offline checks of the private rehearsal. Never contact the relay."""
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import hashlib
import json
import plistlib
import shlex
import unittest
from unittest.mock import Mock, patch

import playtest
import relay_report
import relay_linux
import relay_windows


class ReportChecks(unittest.TestCase):
    sample = (b"Night relay authorized slot 1 of 2\nNight drop clock 7.969 ready\n"
              b"Night online verified 1 private drop pins\nNight online verified 2 field markers\n"
              b"Night online verified result #1, field 100\nNight online rehearsal completed\n"
              b"Night closed relay slot 1, datagrams out 62 in 98\nprivate_fixture")

    def row(self):
        return dict(slot=1, rank=1, signature=hashlib.sha256(self.sample).hexdigest(), partyPins=1,
                    gamePins=2, sent=62, received=98, dropSeconds=7.969, extra="private_fixture")

    def test_summary_only_includes_checked_counters(self):
        result, _ = relay_report.player(self.row(), 2, 2, self.sample)
        self.assertNotIn("private_fixture", json.dumps(result))
        with self.assertRaisesRegex(ValueError, "Field size"):
            relay_report.player(self.row(), 2, 2, self.sample, 32)
        self.assertEqual(result["dropSeconds"], 7.969)
        with self.assertRaisesRegex(ValueError, "changed"):
            relay_report.player(self.row(), 2, 2, self.sample + b"exit")

    def test_different_results_and_unknown_platforms_are_rejected(self):
        for field, value in (("rank", 2), ("partyPins", 2), ("gamePins", 1), ("received", 59), ("slot", 0),
                             ("dropSeconds", 8.), ("platform", "private_fixture")):
            with self.subTest(field), self.assertRaises(ValueError):
                relay_report.player(dict(self.row(), **{field: value}), 2, 2, self.sample)
        with self.assertRaises(ValueError):
            relay_report.report(["../invalid"])


class CaptureChecks(unittest.TestCase):
    def test_log_excludes_screens_and_requires_all_phases(self):
        with TemporaryDirectory() as directory:
            saved = Path(directory)
            (saved/"Logs").mkdir()
            log = saved/"Logs/PromptKnight-Crash.log"
            def lines(*phases):
                return "".join(f"example pacing {p} n=10 ms=192.50 peak=28 over25=1 over50=0 over100=0\n"
                               for p in phases)
            log.write_text(lines("countdown", "drop"))
            with self.assertRaisesRegex(AssertionError, "Missing"):
                playtest.check_frame_log(saved)
            log.write_text(lines("countdown", "drop", "battle", "battle"))
            result = playtest.check_frame_log(saved)
            self.assertEqual(result["battle"],dict(frames=20,ms=385,peak=28,over25=2,over50=0,over100=0))
            (saved/"Shots/sample").mkdir(parents=True)
            (saved/"Shots/sample/frame.png").touch()
            with self.assertRaisesRegex(AssertionError, "Screenshots"):
                playtest.check_frame_log(saved)

    def test_private_trial_is_solo_loopback_only(self):
        args=['trial_01','--clients','1','--party','1','--mode','onlinesolo','--imperfect-trial']
        local=args+['--loopback']
        self.assertTrue(playtest.cli(local).imperfect_trial)
        for other in (args,local+['--mode','online'],local+['--clients','2'],local+['--party','2']):
            with patch('sys.stderr'), self.assertRaises(SystemExit):
                playtest.cli(other)

    def test_timing_needs_a_rendered_local_player(self):
        args = ["duo","--timing","--render","1","--app","test.app","--medic","--report"]
        self.assertTrue(playtest.cli(args).timing)
        self.assertTrue(playtest.cli(args+["--insights"]).insights)
        with patch('sys.stderr'), self.assertRaises(SystemExit):
            playtest.cli(args+['--immediate-sites'])
        self.assertTrue(playtest.cli(args+['--render','2','--immediate-sites']).immediate_sites)
        with patch('sys.stderr'), self.assertRaises(SystemExit):
            playtest.cli(args+['--keep-lobby-bodies'])
        guest=args+['--render','2','--keep-lobby-bodies']
        self.assertTrue(playtest.cli(guest).keep_lobby_bodies)
        # Disabling the startup tracker is reserved for one local process.
        single=guest+['--guest-120']
        linux=['--linux-stage','/qa/game/Saved/Development/Linux','--linux-client','0']
        self.assertTrue(playtest.cli(single+linux).guest_120)
        for other in ([],linux[:-1]+['1'],linux+['--clients','3']):
            with patch('sys.stderr'), self.assertRaises(SystemExit):
                playtest.cli(single+other)
        with patch('sys.stderr'), self.assertRaises(SystemExit):
            playtest.cli(guest+['--immediate-sites'])
        for mode in ['auto','reload','cold']:
            self.assertEqual(playtest.cli(args+['--travel',mode]).travel,mode)
        with patch('sys.stderr'), self.assertRaises(SystemExit):
            playtest.cli(['crew','--travel','cold'])
        with patch("sys.stderr"),self.assertRaises(SystemExit):
            playtest.cli(["solo","--insights"])
        for extra in [["--render","0"],["--windows-stage","/g/Saved/Development/Windows","--windows-client","0"]]:
            with patch("sys.stderr"), self.assertRaises(SystemExit):
                playtest.cli(args+extra)


class MixedPlatformChecks(unittest.TestCase):
    base=['crew', '--clients', '4', '--party', '4', '--app', 'candidate.app']
    linux=['--linux-stage', '/qa/game/Saved/Development/Linux', '--linux-client', '2']
    windows=['--windows-stage', '/qa/game/Saved/Development/Windows', '--windows-client', '1']

    def test_shared_lock_uses_stable_parent_while_unreal_replaces_stage(self):
        for runner, flags in [(relay_linux, self.linux), (relay_windows, self.windows)]:
            with self.subTest(platform=runner.__name__), TemporaryDirectory() as tmp:
                fixture = Path(tmp) / 'fixture'
                fixture.write_text('disposable fixture for testing')
                command = ['client', '-NightSandbox', '-NightExercise=online']
                with patch.object(runner.subprocess, 'Popen') as launch:
                    runner.launch(flags[1], '1-3', 'guard', command, fixture, None)
                remote = launch.call_args.args[0][-1]
                self.assertNotIn(fixture.read_text(), remote)
                lock = shlex.split(remote.split('exec ', 1)[1])[:7]
                self.assertEqual(lock, ['flock', '--shared', '--nonblock', '--close', '-E', '75', '/qa/game'])

    def test_three_platforms_share_a_squad(self):
        plan=playtest.cli(self.base+self.windows+self.linux)
        self.assertEqual(plan.remotes, {
            1: ('windows', self.windows[1], '12-15'),
            2: ('linux', self.linux[1], '8-11'),
        })

    def test_single_remote_keeps_legacy_cpu_list(self):
        self.assertEqual(playtest.cli(self.base+self.linux).remotes[2][2], '12-15')
        self.assertEqual(playtest.cli(self.base+self.windows).remotes[1][2], '12-15')
        plan=playtest.cli(self.base+self.linux+self.windows+['--linux-cpus','1,3','--windows-cpus','4-7'])
        self.assertEqual((plan.remotes[2][2],plan.remotes[1][2]), ('1,3','4-7'))
        self.assertFalse(playtest.cli(self.base).remotes)

    def test_invalid_slots_or_builds_never_start_a_game(self):
        for flags in (
            self.windows+self.linux[:-1]+['1'], self.linux[:-1]+['4'], self.linux[:-1]+['-1'],
            self.linux[:2], self.linux[2:], self.linux[:2]+self.windows[2:],
            ['--linux-stage',self.windows[1]]+self.linux[2:],
            self.linux+['--windows-cpus','1'], self.linux+['--linux-cpus','all'],
            self.windows+['--peer-app','another.app'], self.windows+['--closing'],
            self.linux+['--mode','linkgame'],
        ):
            with self.subTest(flags=flags), patch('sys.stderr'), self.assertRaises(SystemExit):
                playtest.cli(self.base+flags)


class RoadChecks(unittest.TestCase):
    def test_editor_shutdown_output_cannot_change_receipt(self):
        with TemporaryDirectory() as tmp:
            out = Path(tmp) / "game.log"
            with out.open("wb") as console:
                console.write(b"game exited")
                console.flush()
                playtest.snapshot_editor_log(out)
                console.write(b" trace server closed")
            self.assertEqual(out.read_bytes(), b"game exited")
            self.assertEqual((out.parent / "editor-console.log").read_bytes(), b"game exited trace server closed")

    def test_road_report_checks_both_views_and_excludes_unrelated_data(self):
        host = ("private_fixture\nNight transfer verified host\n"
                "Night road contact 1500.0 -> 1260.0, lost 60\nNight road verified host 1200 cm, damage 60")
        guest = "Night transfer verified guest\nNight road verified guest 530 cm, damage 60"
        contact = relay_report.road_impact(host, guest)
        self.assertEqual((contact['entryKmH'], contact['exitKmH'], contact['damage']), (54, 45.36, 60))
        self.assertNotIn('private_fixture', json.dumps(contact))
        for h,g in ((host+host, guest), (host, guest.replace("60", "120")),
                    (host.replace("1260.0", "0.0"), guest), (host, "no transfer")):
            with self.assertRaises(ValueError):
                relay_report.road_impact(h, g)

    def test_road_rehearsal_needs_two_opposing_clients_on_local_relay(self):
        flags = ['roadtest', '--road-test', '--party', '1', '--render', '2']
        local = flags + ['--loopback']
        self.assertTrue(playtest.cli(local).road_test)
        for args in (flags, local + ['--party', '2'], local + ['--clients', '3'],
                     local + ['--render', '1'], local + ['--fast-return']):
            with self.subTest(args=args), patch('sys.stderr'), self.assertRaises(SystemExit):
                playtest.cli(args)


class InterruptionChecks(unittest.TestCase):
    def test_outages_only_run_on_disposable_relays(self):
        flags = ['recovery', '--loopback', '--interrupt-relay']
        self.assertEqual(playtest.cli(flags).relay_outage_ms, 1300)
        for duration in (1, 8000, 15000):
            opts = playtest.cli(flags + ['--relay-outage-ms', str(duration)])
            self.assertEqual(opts.relay_outage_ms, duration)
        for args in (flags + ['--relay-outage-ms', '0'], flags + ['--relay-outage-ms', '15001'],
                     flags + ['--clients', '1', '--party', '1'], flags[:-1] + ['--relay-outage-ms', '500'],
                     ['recovery', '--interrupt-relay', '--relay-outage-ms', '500']):
            with self.subTest(args=args), patch('sys.stderr'), self.assertRaises(SystemExit):
                playtest.cli(args)


class PartyChecks(unittest.TestCase):
    def test_match_slots_start_together_inside_the_queue_window(self):
        self.assertEqual(playtest.launch_gap(4, 0), 1.25)
        for count in (9, 12, 32, 100):
            for lead in (0, 3, 6, 9):
                gap = playtest.launch_gap(count, lead)
                self.assertGreater(gap, 0.)
                self.assertLessEqual(gap * (count - 1 - bool(lead)) + lead, 10.01)

    def test_large_party_requires_loopback(self):
        with self.assertRaises(SystemExit):
            playtest.cli(['crew','--large-party'])
        args=playtest.cli(['crew','--loopback','--large-party'])
        self.assertEqual((args.party,args.clients,args.render),(7,7,3))
        self.assertFalse(args.force_start)
        self.assertTrue(playtest.cli(['crew','--loopback','--large-party','--force-start']).force_start)
        with self.assertRaises(SystemExit):
            playtest.cli(['crew','--force-start'])
        self.assertFalse(args.screening)
        self.assertTrue(playtest.cli(['crew','--loopback','--large-party','--screening']).screening)
        with self.assertRaises(SystemExit):
            playtest.cli(['crew','--screening'])

    def test_substitution_requires_private_party(self):
        for choice in ('auto','manual','expire'):
            flags=['crew','--loopback','--substitution',choice]
            with self.assertRaises(SystemExit):
                playtest.cli(flags)
            self.assertEqual(playtest.cli(flags+['--large-party']).substitution,choice)

    def test_contested_handoff_only_kills_local_test_client(self):
        flags=['crew','--loopback','--large-party']
        stress=['--contested','--abrupt','--lag-ms','150']
        with self.assertRaises(SystemExit):playtest.cli(flags+stress)
        flags+=['--substitution','manual']
        args=playtest.cli(flags+stress)
        self.assertEqual(playtest.cli(flags+stress+['--interrupt-relay']).relay_outage_ms,1300)
        self.assertEqual((args.party,args.clients,args.lag_ms,args.abrupt),(9,9,150,True))
        for extra in (['--app','build'],['--lag-ms','-1'],['--lag-ms','301']):
            with self.assertRaises(SystemExit):playtest.cli(flags+stress+extra)

    def test_full_field_uses_a_distinct_identity_per_client(self):
        names = playtest.fixture_names(100)
        self.assertEqual(len(names),100)
        self.assertEqual(len(set(names)),100)
        self.assertEqual(names[:2],['indigo','juniper'])
        self.assertEqual(playtest.fixture_names(9),names[:9])
        self.assertEqual(100,playtest.cli(['full','--clients','100','--party','4']).clients)
        for count in (0,101):
            with self.assertRaises(ValueError):
                playtest.fixture_names(count)

    def setUp(self):
        self.rows = [
            dict(slot=slot, partyPins=1, gamePins=2, rank=rank, dropSeconds=7.9,
                 rescue=True, team=dict(players=2, revives=1, returns=1))
            for slot, rank in ((2, 3), (3, 3), (0, 1), (1, 1))
        ]

    def test_full_field_has_an_eligible_skin_for_every_slot(self):
        fresh = dict(locker=[dict(id='sol',wins=0)],assigned=dict(id='my_trial'))
        kept = dict(locker=[dict(id='sol',wins=2)],assigned=dict(id=''))
        for slot in range(100):
            self.assertEqual(playtest.fixture_skin(slot,'sol',fresh),'my_trial')
            self.assertEqual(playtest.fixture_skin(slot,'trial',kept),'sol')

    def test_peer_uses_selected_release(self):
        with TemporaryDirectory() as tmp:
            values = SimpleNamespace(app=Path(tmp) / "a", peer_app=Path(tmp) / "b")
            for app, version in ((values.app, "0.7.0"), (values.peer_app, "0.7.1")):
                contents = app / "Contents"
                (contents / "MacOS").mkdir(parents=True)
                (contents / "MacOS/PromptsNight").touch()
                (contents / "Info.plist").write_bytes(plistlib.dumps(dict(CFBundleShortVersionString=version)))
            self.assertEqual([playtest.version_of(playtest.build_for(values, i)) for i in range(2)],
                             ["0.7.0", "0.7.1"])
            values.peer_app = None
            self.assertEqual(playtest.build_for(values, 1), values.app)

    def test_later_party_can_host(self):
        playtest.verify_parties(self.rows, 2, True)

    def test_independent_clients_must_agree(self):
        for key, value in (("slot", 1), ("rank", 1), ("partyPins", 4), ("gamePins", 4),
                           ("dropSeconds", 6.4), ("rescue", False)):
            with self.subTest(key=key), self.assertRaises(AssertionError):
                playtest.verify_parties([dict(self.rows[0], **{key: value}), *self.rows[1:]], 2, True)
        self.rows[0]["team"]["returns"] = 0
        with self.assertRaises(AssertionError):
            playtest.verify_parties(self.rows, 2)

    def test_failed_launch_still_signs_out(self):
        with TemporaryDirectory() as tmp:
            opts = playtest.cli(['local', '--port', '18000', '--clients', '1', '--party', '1'])
            session = Mock()
            fixture = ({"username": "pkqa_fixture", "email": "fixture@example.test"}, session)
            def configure(n, size, accounts):
                accounts.append(fixture)

            def broken_launch(opts, dest, accounts):
                token, _ = playtest.files(dest / "0", "local0")
                token.write_text("a" * 64)
                raise OSError("game failed to start")

            with (patch.multiple(playtest, ROOT=Path(tmp), configure=configure, run_game=broken_launch),
                  patch.object(playtest.requests, "Session") as logout,
                  patch.object(playtest, "request", return_value={"queued": False}) as api):
                with self.assertRaisesRegex(OSError, "failed to start"):
                    playtest.main(opts)
                logout.return_value.__enter__.return_value.post.assert_called_once()
                api.assert_called_with(session, "logout", {})
                session.close.assert_called_once()
                self.assertFalse(list(Path(tmp).rglob("*.session")))


if __name__ == "__main__":
    unittest.main()
