# PromptKnight online play

[Play guide](Play.md#play-with-friends) · [Skin studio](https://promptknight.fun/studio) · [Download for Apple silicon](https://promptknight.fun/download/mac) · [Release receipt](../Proof/Validation/Online/Release.json)

## Public standings

The [leaderboard](https://promptknight.fun/leaderboard) ranks players by wins, then eliminations. Players tied on both share a place. Search preserves each player's rank within the selected mode and time period. Last seven days uses a rolling window. The page refreshes every 30 seconds.

`GET /v1/leaderboard` accepts optional `mode=solo` or `mode=party`, `period=week`, a username fragment in `q` and a one-based `page`. Each row contains only rank, username, wins, eliminations, matches and average place. Test accounts and players with no recorded rounds in the selected period stay off the board.

A player's name links to `/players/{username}`. The public profile and `GET /v1/players/{username}` show all-time standing, solo and party records, the last ten matches in aggregate and the skins the player has won. Each skin has a personal match record. Profiles leave out trials, private references, prompts, match IDs and online status.

The [skin leaderboard](https://promptknight.fun/leaderboard?view=skins) ranks skins by wins divided by appearances, breaking ties in favor of more matches. Each player's result counts once, even when two players use the same skin in one match. The board includes the original cast and played, finished skins kept or returned to the Blender. `GET /v1/leaderboard/skins` supports the same mode, period and page filters, a title fragment in `q` and an optional `min=5` for five or more appearances. Generated portraits are served through a separate route that rechecks public eligibility.

## Parties, squads and spectators

A **party** is an invitation group of up to 100 players and eight observers that enters a match together. A **squad** is a combat team of one to four players. Which squad you play on, whether you play at all, and what you can do in the party are independent.

### Party authority

| Operation | Host | Moderator | Member |
| --- | --- | --- | --- |
| Invite a friend, leave, cancel search | Yes | Yes | Yes |
| Join a squad or observe in an open party | Yes | Yes | Yes |
| Volunteer for automatic substitution on your own squad | Observers only | Observers only | Observers only |
| Choose own seat in a managed party | Yes | Yes | No |
| Open or lock squads, auto group, shuffle or balance | Yes | Yes | No |
| Allow early viewing across party squads for the next match | Yes | Yes | No |
| Move someone, send them to observers or kick them | Any other member | Ordinary members only | No |
| Grant or revoke moderator | Yes | No | No |
| Start matchmaking, including **Start anyway** | Yes | No | No |

Every party starts open. Its first member is host. When the host leaves, the longest-standing remaining member succeeds them. Moderator status lasts for that membership only. A removed player needs a new invitation to return. A new group formed after a wipe starts open with its own host. The first player listed in each squad chooses its drop. The first playing seat runs the simulation. Neither job confers any party authority. The host can observe while a moderator plays on the opposing team.

The numbered frame around a portrait identifies its squad. The glyph on the left is a crown for the host, a shield for a moderator, a pupil for a player or an eye for an observer. A host or moderator who watches also has an eye on their portrait. Open **•••** beside a name for that person’s actions. Kicking requires confirmation. Friendship belongs to the two accounts. Sending or accepting a friend request requires no special party role. Removing someone from a party leaves their friend connections intact.

The server computes `permissions` for the viewer and `role`, `canPromote`, `canDemote`, `canMove` and `canKick` for each row in a private social snapshot. Missing grants mean no permission. The `leader` field is the party host ID. Both UIs consume these decisions. Every operation recomputes authority under the lobby lock, including after a skill lookup. No grants come from the client. Invitations, role changes and formation controls are unavailable while searching or while anyone remains in the match. A returning member can wait, leave or split off. Live reservations stay fixed.

### Party operations

`POST /v1/party?game=1&wire=21` accepts the following actions alongside invitations, ready checks and queue actions. The account website uses the same service without a game heartbeat.

| Action | Input | Effect |
| --- | --- | --- |
| `force` | Selected `skin`, as for `queue` | Start the usual search with unready members. Requires the game client and host permission. |
| `policy` | `mode` of `open` or `managed` | Change who can move themselves. Existing teams stay put. |
| `screening` | `mode` of `on` or `off` | Allow or disable early party viewing for the next match. A change clears ready checks. |
| `promote`, `demote` | `username` | Grant or revoke moderation. |
| `kick` | `username` | Remove another membership. No ban. |
| `join`, `assign` | `squad` from 1 to 100, plus `username` for assign | Move yourself or another person. An unused number creates a squad. |
| `observe`, `bench` | `squad`, plus `username` for bench | Watch a squad with at least one other player, or move someone to watch it. Omitting the number on first assignment picks an occupied squad. |
| `autosub` | `squad` and `mode` of `on` or `off` | Set your own automatic substitution preference for this squad for the next reservation. Available even when squads are locked. |
| `arrange` | `mode` of `auto`, `shuffle` or `balance` | Regroup all players, including host and moderators. Preserve observers. Auto spreads players by join order. Shuffle randomizes order. Balance sorts recent form and reverses direction on each pass. |
| `split` | Returned from a still-live match | Start or join a new party with other volunteers. Queuing or accepting an outside invitation closes that group to later volunteers. |

**Ready checks.** The normal `queue` action still checks every guest’s ready flag. When the party has unready players or observers, only the party host can receive `permissions.forceStart`. The host sees who is waiting and can choose **Start anyway**. Unready members must have reported `available=1` from the current game launch in the last 20 seconds. The game reports this in the menu once the selected skin has synced. Website presence alone is insufficient. The service checks skin eligibility again, then rechecks the party, selections, version and availability under the lobby lock. A forced search leaves guests’ ready flags alone and follows the same seat limits, matchmaking and cancellation rules.

Auto updates when membership changes. Manual choices and one-time arrangements persist until another choice. To stay together, join the same squad. The host or a moderator can regroup all players. Explicit moves, regrouping and departures clear ready checks. When someone joins, existing players who change squads lose their ready flag. Changing open or managed placement or a membership role preserves readiness. Skill uses the latest 20 recorded rounds across modes. For each, add up to eight eliminations and (100 − placement) / 100, then average with five prior rounds worth one point each. The estimate stays on the server. It has no effect on public matchmaking.

A reservation freezes match membership and player or observer seats. The party number groups social contacts within that match. The team number is unique across the match and governs combat. The first playing seat hosts the simulation, even when the party host observes. Player slots precede observers. Each observer follows an occupied squad. If it empties in the lobby, the service attaches the observer to another occupied squad and clears their consent. The wire team identifies the squad even for singletons and observers. In Unreal, the watch side preserves that number while observers have no combat team and solo fighters use solo rules. A party and a squad can be separate audiences for future chat. No chat channels are created here.

**Death view.** Until the squad result arrives, an eliminated player can cycle only through surviving teammates. A missing pawn never counts as a wipe. A party host or moderator can explicitly enable screening before matchmaking. This adds living players from other squads in the same party to the cycle. The initial camera still prefers a teammate. Pings are disabled while screening a party opponent. Chat, scoring, revives and team information retain their usual boundaries. Once the squad is wiped, normal spectating starts with surviving party members. Observers start with the same camera restrictions as eliminated members of their assigned squad. The host sends the squad-out event when the last member falls. Observers cannot send pings.

The service sends `permissions.screening` and the pending `screening` choice to the lobby. A change clears ready flags. At reservation, the lobby consumes the choice, freezes it for that party alone and sends `match.screening` on full snapshots. An absent flag means off. Splitting or editing another party has no effect on live seats. Match clients enforce target selection and ping controls on the normal camera and input paths. This does not prevent sharing information in external calls.

**Substitution.** On a live human departure during deployment or battle, the simulation host checks for connected observers of the original squad. An observer who enabled **Auto sub** gets control immediately, in reservation order if several volunteered. Otherwise those observers have six server seconds to press **E**. The first valid request takes possession. Screening never extends eligibility. The unattended fighter remains vulnerable, stops firing and keeps their equipment. Death, timeout or losing all candidates ends the offer. Without candidates, departure resolves immediately. This cannot revive an eliminated player.

For a dropped connection, the relay allows 20 seconds to reconnect before it marks a seat as departed. The simulation host learns about final departures on its next lobby poll, including polls that skip an unchanged roster. The host closes the corresponding guest connection and runs the usual departure logic. This keeps a short network interruption from opening a substitution offer. Transport seats stay fixed even while an observer controls someone else's character.

Automatic consent clears on a change of squad, a return to playing or a reservation. The service sends the reserved flag only to its owner and the simulation host. The original combat seat keeps its identity, trial and result. The substitute gets no separate score or locker change. A simulation host who leaves play must still serve the match. Losing the host process ends the session.

The lobby admits a party only when player and observer seats both fit. Legacy game clients keep their four-person limit and separate queues. The game host still has to serve live guests. Screening is a camera policy. The simulation host remains trusted and external voice calls are outside the game.

### Local playtest

Run `.venv/bin/python -Bu Server/ops/playtest.py large_party_01 --loopback --large-party --timeout 240` with a fresh tag and a built Development editor. Seven temporary accounts share a private relay. One observes, two trios drop separately, one trio is eliminated, and two guests return to queue together. The test exercises promotion through the host menu, a friend request and a squad lock by the new moderator, squad-only drop markers, spectating, the 100-fighter field, fresh roles on split and unchanged observer stats. It stops after confirming the new search. Run again with a new tag and `--screening` for the moderator opt-in. Before the wipe, the eliminated client cycles in both directions through two teammates by default, or five party players with screening. Both runs also check after the wipe. Add `--force-start` to either run to leave the moderator and simulation host unready. The observing party host uses **Start anyway**. The rehearsal checks their ready flags and selected skins. Add `--substitution manual`, `--substitution auto` or `--substitution expire` to exercise the **E** prompt, advance consent or timeout. Each verifies the observer’s camera set before and after the wipe. For the full service limit, TestPartySeatsAndObservers uses 108 real local relay connections without running 108 copies of Unreal.

To test a crash under contention, use a new tag for each run and choose `auto`, `manual` or `expire`.

```sh
.venv/bin/python -Bu Server/ops/playtest.py contested_01 --loopback --large-party --timeout 260 \
  --substitution manual --contested --abrupt --lag-ms 150
```

Two observers on the departing fighter’s squad compete for one seat. A third watches from the opposite squad. Add `--screening` to allow cross-squad viewing while keeping substitution squad-only. The harness kills only the designated local editor child after deployment. It checks the original fighter’s score, the observer accounts, the number of controllers and the substitute’s map ping. The lag setting adds packet delay in each direction on every guest. Measured round trips also include simulation and replication time. To test recovery before the handoff, add `--interrupt-relay`. The service cuts the host and first guest connections in turn and the harness checks that both return to their own seats.

## Canceling a party search

The host can cancel a search and start another without asking everyone to ready up again. Teammates keep their selected skin and ready status. The host can switch skins. If a teammate withdraws readiness, the host can wait for them or use **Start anyway** when available. A new search checks online status and game compatibility again.

## One trial per match

An account can queue with a skin it has won or its one assigned trial. The game calls `GET /v1/locker?draw=1` to read both the inventory and this assignment. The server persists the assignment across sessions. Repeating a request, changing devices or canceling a queue cannot roll a new skin. The Blender endpoint returns the same assignment. Stock comparison meshes stay in the lab.

An operator can feature a finished Blender skin for one player via `featured_trials`. This gives the player one trial without a win, keeps their other requests waiting and leaves any active match reservation unchanged. Personal prompts otherwise receive their first trial automatically, oldest first. Otherwise the draw includes unwon house skins and public Blender entries. Public draws share only finished art, the title and checksums. Prompts and references stay private. A result consumes the assignment in the same database transaction that records the score. A first place grants permanent use. Playing an earned skin leaves an unused draw in place.

The local practice arena never reserves a trial. An offline guest has a separate draw saved in the local locker. Solo results still depend on the client reporting a legitimate finish, and party results depend on the match host.

### Animation grades

The studio, admin detail and locker expose `grade` and, when present, `affectedAnimations` on generated skins. A **normal** grade means every required mapping passed. Older completed jobs went through the strict checks and keep that designation. A single camera can inform several actions, so grade by distinct final animations, never by the number of cameras, strikes, warnings or repair attempts.

An **imperfect** trial has one or two localized animation faults after repair. Only the assigned player can enter a match with it. A win keeps it permanently. A loss before that first win removes it from play, including rematches, previews, the lab and future assignments. It cannot enter the Blender. An ordinary lost trial still enters the Blender.

The result transaction retains match and payment history and clears the delivery references. A background task removes each unshared asset from the private origin. It retries failed deletes across restarts. A shared portrait remains available to its other owners. The origin accepts deletion only from the game service for an exact generated skin or portrait key. The worker's separate three-success and three-failure source retention policy is unchanged.

Clients can add `retired=1` to the locker request for an explicit list of their account's discarded IDs. After the results screen closes and downloads finish, the client clears each confirmed trial's downloaded model and portrait. A missing inventory entry alone never triggers file deletion.

For deployment, update the private asset worker and game service first. Then install the matching poller and generator on both lanes. A job that is still rendering keeps its original generator. The poller checks the finished package against its grade report and requires the matching final repair decision for an exception.

### Skin history and previews

The game opts into skin history with `GET /v1/locker?draw=1&history=1`. The response combines the player's own results for each design with aggregate counts. The service keeps prompts, image references, sketches and fitted previews private. A player can see their in-progress preview only while they own that job. A preview never enters the public asset cache.

When the service offers a former trial as an opponent, the match reserves its identity. A qualifying elimination can enqueue a second chance. The server checks the reserved opponent, result and ownership before granting a retry. A retry uses the normal trial and win rules. It cannot replace an outstanding custom assignment. As with ordinary results, the match host reports which player made the elimination.

## Public rigging walkthrough

[How skins are made](https://promptknight.fun/rigging) ships in a site or full deployment. The [packager](../Server/ops/rig_story.py) reads the checked-in exhibit, skill ZIP and sample film from the same checkout as the site. It checks the archive and compares the sample movie before bundling it. Keep the full checkout when staging the site. Player jobs and admin reports stay private.

Open [the standalone comparison](../Proof/FromPrompt.html) locally or run the following from the repository root with Chrome and Playwright installed. The browser exercise checks the server's content policy, animation controls, first and repaired meshes, video fallback and downloaded ZIP.

```sh
cd Server
PK_TEST_BROWSER=1 PK_TEST_PYTHON="$PWD/../.venv/bin/python" go test -count=1 -run '^TestRiggingBrowser$' .
```

## Multiplayer compatibility

Deploy the lobby with wire 21 support before rolling out the large-party client. The lobby keeps each wire in its own 100-seat field, including private playtests. Friends on different versions can still form a party. Matchmaking requires the same wire, so after updating, ready up again in the existing party.

| Client | Lobby wire | Unreal handshake | Compatibility boundary |
| --- | --- | --- | --- |
| Squad observers | 21 | `0.9.0-island.7` | Squad-linked observers, screening, voluntary substitution and departure RPCs |
| Large parties | 20 | `0.9.0-island.6` | Separate combat squads, social grouping and observer roles |
| Headwaters and throwable supplies | 19 | `0.9.0-island.5` | Terrain and harvest layout, throw input and projectiles |
| Optical sights with waterways | 18 | `0.9.0-island.4` | Trigger input and optical launch geometry |
| Waterways | 17 | `0.9.0-island.3` | Riverbank tree collision and damage indices |
| Ramp and wind update | 16 | `0.9.0-island.2` | Vehicle snapshots and movement |

0.9.1 uses `wire=15` and the Unreal handshake `0.9.1`. Supply selection and midair boosts changed how clients communicate with the host. The service keeps earlier versions in separate 100-fighter pools. Update everyone in your party before you queue.

If an established relay connection drops, keep the game open. The client tries to reclaim its seat for up to 17 seconds. When the host is reconnecting, the lobby reports `hostAway` to the other players. A host who quits or exits the game entirely can’t resume that match.

To test skin download recovery, run `.venv/bin/python -Bu Server/ops/playtest.py recovery_skin --loopback --clients 1 --party 1 --render 0 --mode onlinesolo --imperfect-trial --interrupt-skin`. The isolated service returns a temporary model error, then a damaged portrait. The client must reject both, recover the verified trial and finish the match. The player log records the affected asset, HTTP status, byte counts and attempt number.

To check a temporary outage on a local relay, run `.venv/bin/python -Bu Server/ops/playtest.py recovery --loopback --clients 4 --party 4 --render 0 --interrupt-relay`. The test interrupts the host first, then a teammate, and verifies both seats reconnect and finish. The default outage is 1.3 seconds per seat. Add `--relay-outage-ms 8000` for a longer interruption after the squad drop. In the four-client loopback run, each interrupted seat reconnected on its seventh attempt and all four clients finished. The two uninterrupted players kept their connections.

0.8.8 uses `wire=12` and the Unreal handshake `0.8.8`. Both halves of a match must agree on inventory, wildlife, new terrain and shared rescue progress. Earlier clients still match within their own version.

The inventory development build uses `wire=11` and the Unreal handshake `0.8.7-inventory`. It adds replicated fruit and new inventory actions. The lobby must support wire 11 before these clients can queue. Use the same build throughout a party. Wire 10 remains reserved for shared wildlife.

The 0.8.7 release uses `wire=9` for jump prediction, faster rounds and squad results with skin identities. Its first compatible build is 0.8.7.

Versions 0.8.1 through 0.8.6 share `wire=8` for shared pickups, vehicle impacts and party controls. Their Unreal handshake uses the first compatible project version, 0.8.1. Engine and serializer checks still apply. Keep the wire number and first compatible build together in `NightNetProtocol` and bump both for incompatible changes. The displayed version and updater continue to use the release number.

Wires 7 through 11 each have a separate pool, starting with 0.8.0 on `wire=7`. Each pool supports **100 seats** in a match and up to **four people** per party. The matchmaker admits whole parties. Every unclaimed seat becomes a bot at launch. A closed party remains on the same team. A full human match therefore needs no bots. Existing versions retain their original field sizes in separate matchmaking pools. Load and network capacity still depend on the listen host, the relay and each client's connection.

Version 0.7.9 uses `wire=6` for weapon upgrades and updated terrain collision. Versions 0.7.7 and 0.7.8 use `wire=5` for timed revives and recovery tokens. Versions 0.7.0 through 0.7.6 use `wire=4` for island events, new vehicles and skin history. The 0.6 client uses `wire=3` for the new car controls and projectile messages. Mac and Linux players on 0.5.0 and 0.5.1 share the earlier `wire=2` queue. All pools use the same accounts, friends and lockers. Matchmaking separates them in public and private queues. If your party has both versions, update everyone before queuing. An incompatible group gets an upgrade notice and keeps its draws.

The Motion Lab tab and shortcut are available in local development builds. The production service grants access to a single configured account in the authenticated game profile. Set `PK_MOTION_LAB_ACCOUNT` to its stable ID in the private deployment settings. Omitting it disables public client access. This has no effect on Skin Studio, the free queue or rapid orders.

Use **All Skins** in Motion Lab to preview any finished skin. `GET /v1/lab/skins` requires the designated account's native game session. It paginates 128 records at a time. Each record contains a public title and package and portrait identifiers. The game requests the portrait grid on demand and downloads the full model only when selected. This operation never assigns a trial or changes an account's locker.

### Operator dashboard

Set `PK_ADMIN_ACCOUNT` to a stable user ID to enable [the dashboard](https://promptknight.fun/admin). The deployment tool reads this value from the private `Saved/QA/Ops/admin-id` file. Leave it unset to disable access. Only a valid browser login for that user can open the dashboard, read snapshots or fetch its portraits. The game and worker credentials have separate scopes.

The dashboard lists players, active games, the skin catalog and both queues. Select a player to see their stats and requests. Running jobs appear above waiting jobs in each lane. The catalog combines the bundled cast, alternate studies and completed player creations. Signed-in clients from 0.7.7 report local solo and practice activity. Anonymous offline games cannot appear here. Request text and queue details are private operator data.

**Players → Account type** changes reporting for one exact username. Choose **Test** to hide the account, or **Player** to restore it. Only the signed-in browser administrator can change this setting. Test accounts disappear from totals, search results, live seats and their Studio requests, including failed attempts. A mixed party still shows its real players. Queue estimates still account for the time occupied by test jobs. The setting leaves all sign-in rights, billing, matches and skin ownership intact.

The public playtest tool marks its own new fixtures over the operator connection. To match existing fixtures, run `.venv/bin/python Server/ops/fixture_accounts.py`. It checks fingerprints derived from the private fixture records and returns counts. Add `--apply` to tag verified accounts. A similar-looking username alone never affects visibility. Explicit dashboard choices survive future imports.

In **Queue**, each row shows what the player typed, their reference if attached and the current drawing. Open any request from the queue, catalog or failed list to enlarge the inputs beside the motion preview. A retry can include an **Earlier sketch**. If the worker resumed after choosing a drawing, it checks the model’s binding record for the selected plate. An art failure before selection can show the first draft. A missing drawing stays labeled as missing. Older requests retain only the text and artwork that survived cleanup.

The comparison uses private, re-encoded thumbnails up to 448 pixels across. Only the browser administrator session can fetch them. The worker deletes the reference at settlement. A reference thumbnail expires after three newer completed requests in its outcome group (success or failure). Canceling deletes the comparison. The generated sketch stays with the request. To check coverage on older jobs, run `python3 Server/ops/admin_history.py <release> --mode sketch`. Add `--apply` to insert only missing generated sketches whose job and output still match. Neither mode reads reference uploads.

The **Failed skins** view opens each request in a private Studio dialog. Play or scrub the most recent saved motion preview and inspect the checks and repair history. A failed action can have a playable draft. A request that stopped before a fit may only have a drawing or a reason for stopping. The service retains a small rendered review separately from the raw production files. Preview images and motion sheets require the same administrator browser session as the dashboard.

**First attempts** covers the latest 100 designs with an initial result, ordered by request number across both queues. A design keeps its original result even while an operator retries it. **Later retries** shows how many designs the newest retry recovered. Pending and canceled retries appear separately. Replaying one request twice never counts it twice. The first-attempt rates use only supported, non-policy records from worker revision 89 onwards. Compare **Sent to Astra** against all tracked requests and **Failed after Astra** against requests handed to the agent. A denominator of zero has no measured rate. See the [operator checks](SkinQA.md#learning-from-a-failed-fit) for a report by revision.

### Weapon balance

[Weapon balance](https://promptknight.fun/admin?view=weapons) groups results reported from 0.8.4 onward. Select the build, period, mode and shooter population before comparing weapons. Each of the 15 gun variants has five rarity levels. The gun totals exclude hammers, vehicles and barrels. **Vs. players** counts eliminations of human targets. It is independent of the shooter filter.

Use **Shots** and **Elims** together. A common weapon can account for many eliminations because players find it often. Check damage per shot and eliminations per 100 shots within a weapon family, and check the size of the sample. The projectile keeps its variant and rarity in flight if the shooter switches weapons. The game records effective damage and separates knockdowns from elimination credit.

The service accepts one bot summary per match with the last human result. Test accounts are excluded. Missing bot summaries, older clients and unreported rounds can leave gaps. Earlier results contain no breakdown by weapon. The [validation rules](../Server/weapons.go) discard malformed counters independently of match scores. These are client observations for tuning. They never grant wins, unlocks or loot.

### Departures

When the native client closes in a lobby, it releases the current party seat. A launch identifier protects a newer game from a delayed exit request. The server also expires stale native lobby presence.

After a full elimination, a player can leave early and lock in their individual result. A still-living teammate continues. Retiring the listen host keeps the local simulation running for remaining connections. The application must stay open until the match ends. When no players remain the service closes the relay and retains a four-minute score submission window. A reconnect grace period applies to interrupted sockets.

## What runs where

| Component | Responsibilities | Durable data |
| --- | --- | --- |
| Unreal on Mac, Linux and Windows | Draw the island, simulate bots and combat on the host, relay game traffic, verify downloaded models | Separate guest and account lockers, pending results and downloaded skins. macOS uses Keychain, Windows uses a local per-user Credential Manager entry and Linux uses the desktop keyring or the Linux session keyring. Each stores only a game session token. |
| [Go service](../Server) on the game host | Accounts, browser sign-in, parties, matchmaking, WebSocket relay, game results, queue, Stripe callbacks and asset delivery | `/var/lib/promptknight/game.sqlite` and `release.json` |
| Caddy | Serve HTTPS for promptknight.fun and redirect www | Managed TLS configuration and the isolated PromptKnight site block |
| Cloudflare | Private R2 bucket behind a scoped [Worker](../Server/ops/assets.mjs) | Portraits, animation bundles, versioned Mac, Linux and Windows builds and their binary patches |
| Sabin | Two outbound queue workers. Both use Sabin for TRELLIS.2, rigging, landmark training, fitting, quality checks and export. The free worker also draws sketches and renders video locally. | Private job directories, model weights and verified camera receipts |
| fal | Rapid only. [Sketch and visual review](../Tools/Forge/fal_sketch.py), then [parallel 480p H3 Max Turbo video](../Tools/Forge/rapid.py). | Sketch requests include the prompt and any resized reference with metadata removed. Video requests use generated views of the character. |

Players install the app without an editor, SSH account or cloud credential. They can play offline in the guest locker. A signed-in player opens the browser to approve a short-lived game code. The service issues a separate token for the game. No password is typed into Unreal. The download dialog displays the SHA-256 and warns when the Mac ZIP lacks an Apple notarization ticket.

The VPS does not run an Unreal simulation. Each public match gives one player a listen server and a roster of reserved seats. The other players and host connect out to the relay. The host controls the simulation. If the host disconnects, the game cannot migrate to a different host. Treat these as casual games. The service can check membership and deduplicate reported results, but has no independent simulation to verify them. Signed-in solo outcomes are also client-reported. A competitive service would need authoritative simulation.

## Deployment checks

All commands run from the repository root on the operator’s Mac. The current deployment has DNS and HTTPS set up. Set `PK_DEPLOY_HOST` to an SSH alias or `user@host` before deploying, and `PK_SERVER_IP` to the origin IPv4 address for DNS provisioning. The Python tools also read these settings from the untracked file `Saved/QA/Ops/hosts.env`. Use an SSH config alias named `sabin` for the GPU machine or set `SABIN_HOST` for the studio and worker installers. Treat `Saved/QA/Ops`, `Saved/QA/LiveGame` and every worker job directory as private. Keep provisioning credentials, raw job receipts, test profiles and game session files out of the website and app.

```sh
curl -fsS https://promptknight.fun/v1/health
curl -fsS https://promptknight.fun/v1/queue
curl -fsS https://promptknight.fun/v1/release
ssh -T "$PK_DEPLOY_HOST" 'systemctl is-active promptknight caddy'
ssh -T sabin 'systemctl --user is-active promptknight-worker@free promptknight-worker@rapid'
```

The service listens on `127.0.0.1:17490`. Caddy serves the website and upgrades relay connections. The service runs as `promptknight` with a private state directory. Keep a consistent SQLite backup before migrations. Use SQLite’s online backup API to include committed data still in the write-ahead log. Back up the release receipt separately and retain the immutable objects while that build is supported.

```sh
(cd Server && go test -race -count=1 ./...)
.venv/bin/python Server/ops/deploy.py site
```

The operator supplies `Server/site/assets/jacobs-gpu.jpg` (1024 × 1365) for the Studio's queue explanation. Git excludes the office photo. A deployment from a clean checkout carries that file forward from the prior site. The offline layout test uses a placeholder of the same size if the photo is absent.

Site-only deployment switches the site path without restarting the relay. Use `.venv/bin/python Server/ops/deploy.py service` for a binary-only change between matches. Use `.venv/bin/python Server/ops/deploy.py full --payments=live` for the full live site, configuration and service. Select `--payments=sandbox` for a test installation. It builds Linux amd64, tests the service, installs its files over SSH, checks health and restores the previous release if startup fails. A restart disconnects live sessions and clears transient party and match reservations. The installer preserves the other Caddy sites. Keep the Cloudflare account token and the R2 publish credential on the operator’s Mac. Never put either into the game or browser.

## Binary patches

Follow the [update checklist](Updates.md) for desktop releases. Keep each tested archive. For updates from 0.7.0 onward the publisher reconstructs the new install from the previous one, uploads both the full game and its signed update and verifies both downloads.

## Publishing a notarized Mac build

1. Set the project version, build Shipping, then run `bash Tools/archive.sh Shipping --candidate`. Test the candidate, sign it with Developer ID, submit it for notarization and verify the stapled ticket using the [Mac release procedure](Mac.md).
2. Test a new locker and an upgrade with `.venv/bin/python Tools/check_app.py --developer-id --assets --publish --upgrade-from 0.7.4`. The old release must have a fresh test fixture in `Saved/Tests/Archive`. [The latest locker check](../Proof/Validation/Archive.json) preserved all 35 skins, selected character, ownership, per-skin totals, Blender history and settings. For later builds, pass the actual previous version.
3. Run `.venv/bin/python Server/ops/publish.py stage --developer-id`. It checks the build receipt, scans the bundle, verifies the signature and tests extraction of the ZIP.
4. For a new multiplayer protocol, [publish all three platforms together](Updates.md#coordinated-multiplayer-releases). For a compatible Mac-only update, run `.venv/bin/python Server/ops/publish.py publish --developer-id`. Uploads use resumable 32 MiB parts. The publisher checks the entire private object before changing `release.json`. A second full download and a range request go through the public server. Use `verify --developer-id` for a read-only repeat. The publisher rejects a different build at an already promoted version.
5. Check the live web experience with `.venv/bin/python Server/ops/preview.py --production --download --output releaseweb`. The test reads the actual release version, signature warning and checksum.

After the first notarized release, both the publisher and clients require a notarized successor. The publisher checks the ticket again after extracting the ZIP.

## Diagnosing joins

The [offline viewer](../Proof/FramePacing.html#my-log) groups attempts by launch and seat. Match the nine-digit `match trace` line to `relay trace=<number>` in the service journal at the same UTC time. Use the time as well as the number. The number is random and carries no authority. Seat 0 hosts. A guest waiting on host registration can be connected before it has exchanged a single gameplay packet.

The service logs the initial reservation, each accepted seat, its first incoming and outgoing packets, then totals at close. `no_peer` counts packets addressed to an absent seat. `saturated` counts drops at a full destination queue. Rejections before authentication have no trace number. No user identifiers, payloads, travel credentials or addresses belong in these events.

Linux uses Unreal’s bundled curl and certificate manager for the relay. The transport runs on a dedicated thread and gives the game complete packets. The HTTPS upgrade must pass certificate and host checks before the client sends the reservation. In the game log, transport stages 1 through 7 mean setup, upgrade, write, read, authorization, queue pressure and close. HTTP 101 confirms the WebSocket upgrade. `relay ready` confirms authorization. Only the first inbound and outbound datagrams and periodic one-way stalls are recorded during normal traffic.

## Publishing a Linux client

For a multiplayer protocol change, stage the archive and [publish the three platforms together](Updates.md#coordinated-multiplayer-releases). The independent Linux release below assumes compatible multiplayer versions.

Place the tested Linux Shipping archive, its JSON launch report and SHA-256 sidecar in `Builds` on the publishing machine. The Linux build uses x86-64 and Vulkan. The launch check records the actual renderer.

```sh
.venv/bin/python Server/ops/publish.py stage --platform linux
.venv/bin/python Server/ops/publish.py publish --platform linux
.venv/bin/python Server/ops/publish.py verify --platform linux
```

Each platform has an independent release manifest. Staging verifies the bytes against the tested archive. Promotion checks the full private R2 object before atomically changing the live pointer. The server exposes `/download/mac` and `/download/linux` with byte ranges. Append `.sha256` to either route to save the checksum. Only platforms with valid manifests appear in the download dialog.

## Queue operation

The server accepts a prompt and an optional JPEG, PNG or WebP reference. It normalizes the image before storage and restricts access to that job. A request ID protects against duplicate submissions. The worker claims the oldest queued job using a single database statement, saves its lease locally and renews it while working. The free poller checks about every 12 seconds when idle and claims again immediately after completion. The lease lasts 180 seconds. The status feed considers the worker offline after 90 seconds without a heartbeat.

The worker checks for 25 GiB free before it claims a new request. A studio below that limit leaves the queue in order and checks local space every 15 seconds. It still renews existing leases, honors cancellations and delivers finished files. A job waiting for storage resumes on its pinned release when the reserve is back.

Free and rapid share one [local retention policy](../Server/worker/retention.py). Sabin keeps the **last three successful skins and last three failed attempts** in separate histories ordered by generation time. Each history spans both queues. A failure keeps whatever the generator produced, including any films, drawings, meshes, tracked poses and per-skin training files. A fourth failure retires the oldest failure. A successful delivery only displaces an older success. Active jobs stay protected. Canceled jobs release their partial work on confirmation. The worker removes uploaded references at settlement for every outcome and keeps playable packages, portraits, previews and small records when retiring sources.

Run `ssh sabin 'python3 -IB - --titles' < Server/worker/retention.py` from the checkout for a read-only inventory. It lists both histories in completion order, with UTC times, film counts and mesh and bind availability. Omit `--titles` for a nameless report. Unsettled jobs and sources trimmed before the policy changed do not occupy slots.

A restart retries unfinished cleanup. Both queues check their outstanding claims and take the same job locks as the renderer. Cleanup verifies each completed package and portrait before and after removal. It only removes a separate sculpt when both copies of its build record agree. Delivery to the locker, ownership, the shared model library and published downloads are unaffected. A retained playable file can be downloaded again, but rebuilding a trimmed skin from its original takes is no longer possible.

An account can cancel its own free job while it waits or runs. The server removes its reference, prevents publication and frees the queue position in one database update. On its next heartbeat or reconnect the worker confirms the canceled reservation, stops that job’s private systemd scope, verifies the run lock and removes its reference. A network timeout or a stale reservation cannot trigger a stop. Completed and paid jobs are protected. Pending checkout still uses Stripe session expiration.

Run `python3 -B -m unittest discover -s Server/worker` to test storage, restart, settlement and cancellation with mock responses. On Linux, prefix the command with `PK_TEST_SCOPES=1` to include two exercises using the systemd user manager. The tests run temporary worker services and render scopes without making game server requests.

The estimate includes the active worker’s remaining time plus the mean duration of up to 12 recent jobs for each queued player ahead and the player’s own request. On a single GPU the free and rapid workers use a common lock. Free work can yield between GPU stages and camera takes. Rapid service is prioritized, but it can wait for an in-progress GPU stage. After the final camera check, the production worker [releases the card](Production.md#restart-during-the-final-edit) while finishing that skin on the CPU. [Measured camera and queue timings](Production.md#what-480p-changes) explain the ten-minute production target.

Stage a new pipeline on Sabin with `NIGHT_READERS=trellis03 bash Tools/publish-forge.sh --stage`. Review its checks. The interactive studio and the two queues select their releases independently. Once both queues are idle, run `.venv/bin/python Server/ops/workers.py <staged-directory-name> both --keep-credentials`. For the first install or a credential rotation, omit `--keep-credentials`. The installer checks both saved release pins and the version logged by each current service process. To repeat that check without restarting anything, replace `--keep-credentials` with `--check`. Existing jobs resume against their original release. The two lanes have separate credentials. Keep all job directories and provider journals private and monitor available disk space. Interrupted paid camera submissions should be collected using their receipts. Do not delete the queue journal to force another submission.

### Retrying a technical failure

After diagnosing a failed **free** request, run `python3 -B Server/ops/retry_skin.py SEQ` from the operator checkout. This checks the original request and local receipt against the deployed worker revision. It prints whether both queues are idle. Only retry an eligible job after reviewing the prompt and confirming that the new generator addresses the issue. An image-only request whose original photo has expired needs a new upload.

Add `--apply` for a single retry. The operator verifies the worker is idle, prepares a fresh attempt under the same key, and retains the previous working set inside the normal retention window. A final transaction rechecks all lanes, account, payment fields and request identity before admitting the job. A new arrival wins. If that happens, repeat the same command at the next quiet interval. No scheduled task or new charge is involved. An anonymous report keeps the first result in its original cohort. The separate `replays` counts in `Tools/SkinQA/rig_outcomes.py` tell you which retries reached a player. A text retry uses the original prompt when the reference has expired. It cannot reproduce details that only appeared in the upload.

A fresh, reviewed free retry can carry the first generated sketch into the new drawing step. A surviving player reference takes precedence. The server checks the lease, first outcome and thumbnail digest. The worker accepts only a verified image for this request, records it under `Repair/guide.png` with a matching receipt and marks `guided_retry` in `choices.json` when used. The guide expires with the working set. The worker can relax the pose after two unusable views. Check the earlier sketch, selected sketch and motion separately in the admin detail. A guide is a visual reference, with no guarantee of identical geometry.

To preserve a particular drawing and mesh, use `--sculpt` with a standard candidate (0–3), a new reconstruction (6 or 7), the second open pose (9) or a face repair (10 or 11). For the first open pose (8) use `--open-pose`. A replay uses the same approved sketch and seed. It never restores an expired upload from an alternate folder. Use the candidate ID from the original sealed receipt. The dry run checks eligibility. With `--apply`, the worker copies that candidate into a private staging directory, checks the hashes and recomputes the bind on CPU before admitting the job. An unverified fit stops the retry. It never falls back to a new draw or sculpt. The previous working set expires under the same three-success and three-failure limits.

For a **motion** failure with preserved footage, use `--motion` instead of a sculpt selection. The dry run checks the type of failure, recording inventory and receipt identities. On `--apply`, the staging copy must validate the old request, binding, mesh, reader, surface, camera cues, videos, detections and fits. Only the worker revision and its receipt link change. An incomplete copy stops before admission. The worker starts with the verified observations and repeats the motion edit, contact and deformation checks, portrait and package export. It skips sketching, sculpting and filming. A partial render, planner verdict or old package cannot authorize publication.

For a failed **hammer** check with a sound original bind, `--recordings` tests that actor's retained rehearsal again. It requires the original motion reader, camera cues, film and measurements. This path does not change the rig. If shoulder, elbow or palm placement caused the failure, use a verified sculpt and a fresh bind instead. Check the remaining weapon poses as well as the hammer.

## Rapid checkout

The [Skin Studio](https://promptknight.fun/studio) offers one Rapid generation for **$5 USD, tax included**. Stripe Managed Payments can display a localized total at checkout. The free queue still runs on the local GPU. Both routes create a trial skin under the same win-to-keep rule. The information button beside the queues explains the [typical cost of 42 video takes](Production.md#what-480p-changes). Retakes can raise that cost.

The [payment handler](../Server/payments.go) creates Checkout from the server's configured price. A stale browser offer must refresh before switching modes or amounts. The service verifies the event signature, environment, order reference, metadata, line item, quantity, currency, price and payment status. Only a confirmed payment can queue work. Duplicate callbacks are safe. A delayed payment stays pending until settlement. If generation fails, reconciliation requests the full refund and tracks it through Stripe. See [Checkout fulfillment](https://docs.stripe.com/checkout/fulfillment) and [Managed Payments](https://docs.stripe.com/payments/managed-payments/update-checkout).

Keep the PromptKnight sandbox and live secrets on the operator machine. `Server/ops/stripe_setup.py` defaults to the sandbox. Add `--live` to select the production merchant. Use `--check` to verify the existing account, one-time price and signed webhook. Provision without `--check` only when setting up that environment. Keep the two generated configuration files private. A full deployment requires an explicit choice of environment. Site and service updates preserve the running configuration.

| Check | Coverage |
| --- | --- |
| `cd Server && go test -race ./...` | [Payment fixtures](../Server/payments_test.go) cover fulfillment, cancellation, idempotency and refund handling. |
| [Stripe sandbox test](../Server/stripe_sandbox_test.go) | Exercises test payments and refunds with a test key. It does not render a skin. |
| `.venv/bin/python Server/ops/checkout_check.py --new --live` | Creates an unpaid live Checkout for a QA account, verifies the amount and retry URL, cancels it and checks event delivery. No card or generation job is submitted. Omit `--live` on a sandbox deployment. |
| `.venv/bin/python Server/ops/test_queue_info.py` | Offline browser checks for pricing, keyboard access, mobile layouts and preserved form state. |

A successful sandbox checkout through the studio can still trigger paid fal work. Use `.venv/bin/python Server/ops/tester.py` to review the designated sandbox player. Change it with `--username` or clear it with `--disable` before a full sandbox deploy. Drain pending payments and refunds before switching merchants.

## Multiplayer verification

| Scenario | Verified behavior |
| --- | --- |
| [Seven relay tests for 0.8.2](../Proof/Validation/Online/Relay082.json) | Mac, Linux and Windows each hosted a four-player squad. Two further duos completed a revive and an ambulance return. Mac clients on 0.8.1 and 0.8.2 joined each other in both host orders. The Mac clients rendered the game. Linux and Windows under Wine ran headless. |
| [Two local 0.8.1 road tests](../Proof/Validation/Online/Road081.json) | Two clients transferred the same rifle, upgrades and 11 rounds. Both reported one 60-damage impact per test. At 52 km/h the driver continued at about 46 km/h and the other player travelled over 14 m. |
| [Four 0.8.1 clients on the public relay](../Proof/Validation/Online/Relay081.json) | One party joined a 100-fighter match with one shared drop selection, four separate in-match markers and matching results. Two Mac clients rendered the game. Linux and Windows under Wine ran headless. |
| [Five 0.8.0 matches](../Proof/Validation/Online/Relay080.json) | Four, six and twelve Unreal clients joined matches with 100 total fighters. The Mac, Linux and Windows builds each hosted. All 41 guests received eight seconds to choose a drop. |
| [Twelve 0.7.9 parties](../Proof/Validation/Online/Relay079.json) | Mac, Linux and Windows each hosted a four-player squad and a recovery drill. Every guest saw eight seconds on the map. The tests also cover a host or guest leaving early, an immediate return to the lobby, a host reloading the world and both final-duo tracks. |
| [Two people](../Proof/Validation/Online/Duo.json) | One teammate fell before the final fight. Both received first place. |
| [Party against an opponent](../Proof/Validation/Online/Match.json) | Four teammates shared markers and placement. The opponent only saw their own pin. |
| [Two parties of four](../Proof/Validation/Online/Squads.json) | All eight people saw four party pins and synchronized their results. |
| [Immediate return](../Proof/Validation/Online/Return.json) | Host requested the party as soon as the result arrived. Every client returned with the recorded result. |
| [Revive and ambulance](../Proof/Validation/Online/Rescue.json) | A duo recovered one downed player and brought one eliminated player back. Both clients recorded the same totals. |
| [Final duel](../Proof/Validation/Online/FinalDuel.json) | Two duos played through a squad wipe and the last fight. Each team agreed on its match report. |
| [Both final music cues](../Proof/Validation/Online/LastLantern.json) | The Mac 0.6.0 Development build played *Last Ferry* with two opponents left. Each seed then played its own take of *The Last Lantern* in the recorded game mix. |
| [Driving and passenger checks](../Proof/Validation/Online/Driving.json) | Two four-player matches covered all four cameras. The passengers fired and reloaded in motion, kept their seats after the driver left and fired again. |
| [Riding the express](../Proof/Validation/Online/Transit070.json) | A remote passenger rode the cable, looted a coach moving at 19.3 m/s and stepped onto its open chest. The guest stayed on the deck for all 1,472 samples of stationary riding across three runs. |
| [Release 0.7.4 parties](../Proof/Validation/Online/Relay074.json) | Mac 0.7.3 and 0.7.4 hosted one another. Mac and Linux 0.7.4 did the same. Each round included an eight-second drop, two markers, a revive and an ambulance return. Both players agreed on the result. |
| [Release 0.7.4 on LAN](../Proof/Validation/Online/CrossPlay074.json) | Mac and Linux each hosted a 32-fighter match. Both players finished both rounds. |
| [Release 0.7.3 parties](../Proof/Validation/Online/Relay073.json) | Both directions worked for Mac 0.7.1 and 0.7.3 and for Mac and Linux 0.7.3. Each of the four rounds included an eight-second drop, two markers, a revive and an ambulance return. |
| [Release 0.7.3 on LAN](../Proof/Validation/Online/CrossPlay073.json) | Both platforms hosted and settled a separate 32-fighter match. |
| [Release 0.7.2 parties](../Proof/Validation/Online/Relay072.json) | Mac 0.7.2 and 0.7.1 hosted each other. Mac and Linux 0.7.2 also hosted one another. All four rounds went through the public service and both clients agreed on markers, a revive, a return and the team result. |
| [Release 0.7.2 on LAN](../Proof/Validation/Online/CrossPlay072.json) | Both host platforms completed a 32-fighter round. They shared the 0.7.0 Unreal connection version and checked each binary's patch number independently. |
| [Mixed builds on the relay](../Proof/Validation/Online/Relay071.json) | Mac 0.7.0 and 0.7.1 hosted one another. Mac and Linux 0.7.1 then did the same. All four pairs agreed on the revive, ambulance return and results. |
| [Mac and Linux on 0.7.1](../Proof/Validation/Online/CrossPlay071.json) | Two independent 32-fighter LAN matches. The game build number is checked separately from the shared Unreal handshake version. |
| [Live relay on 0.7.0](../Proof/Validation/Online/Relay070.json) | All eight players across two squads agreed on the results within each squad. Separate Mac and Linux rescue matches recorded the same revive, interruption and ambulance return in both host directions. |
| [Mac and Linux on 0.7.0](../Proof/Validation/Online/CrossPlay070.json) | Both host directions reached settlement on two packaged Development clients in 32-fighter matches. The private LAN test uses separate headless profiles and a loopback tunnel. |
| [Mac and Linux on 0.6.0](../Proof/Validation/Online/CrossPlay060.json) | Two 32-fighter LAN matches finished on packaged Development clients. Each platform hosted once. |
| [Earlier mixed versions](../Proof/Validation/Online/CrossVersion.json) | Linux 0.5.1 and Mac 0.5.0 played over a private LAN test link with the same network version. |
| [Solo exit](../Proof/Validation/Online/Solo.json) | A player left during the drop. The account and local locker recorded the same placement. |

The relay tests use isolated QA matchmaking pools, separate Unreal clients and scripted outcomes. They exercise the public HTTPS and WebSocket services. Both machines in the mixed-platform test were on the same local network. The relay still carried the gameplay traffic. The tests cover client agreement and leave server capacity and geographic latency for separate measurements.

In 0.8.0 the [100-seat service test](../Server/field_test.go) uses 25 four-person parties and real WebSocket connections. It checks admission and message routing. The largest game rehearsal used 12 scripted Unreal clients and 88 bots. Windows ran under Wine. The remaining capacity limit to measure is full game replication with 100 human clients.

One Linux-hosted rehearsal admitted 12 players but missed the drop countdown. Unreal's polling WebSocket driver can send one message per writable callback. A 4 ms service interval could leave outgoing packets waiting behind new ones. The Linux build retains polling for safe shutdown and shortens the target interval to 0.15 ms. The repeat completed with all three squads confirming their drops, field markers and team reports.

The 12 runs on 0.7.9 used protocol 6. All 22 guest clients received the full eight seconds to choose a landing spot. Eleven hosts kept their prepared island. The fourth recovery drill forced the Mac host to reload it. Linux and Windows clients ran headless. Windows used Wine. During the four recovery drills the ambulance doors stayed obstructed. Each returning player appeared on a glider, both clients recorded one revive and one return, and the measured cooldown was 59.98 seconds. The eight-second timers start when the guest sees the map. They measure selection time only.

For a public summary of these checks, use `python3 -B Server/ops/relay_report.py TAG ... --out OUTPUT.json` with tags from the current checkout. Use full squads with `--report`, `--retire` or `--fast-return`. The exporter checks every log against its recorded digest, validates the party totals and copies only approved fields. Keep game logs and account fixtures private.

Test the entire trial and stats path with one disposable account and a copy of Sumi. The fixture declares one imperfect swing, delivers the model through the worker API and launches a 100-fighter solo match. With six previous wins and a forfeit in 100th place, the all-time average should be 106/7, displayed as #15.1. The test checks the client cache, server locker and next draw after the result is saved.

```sh
.venv/bin/python -B Server/ops/playtest.py private_trial_01 --loopback --clients 1 --party 1 --mode onlinesolo --imperfect-trial
```

Use two opponents on a disposable local server to check equipment sharing and road impacts. With a built editor, run the following from the repository root. Use a fresh tag each time.

```sh
.venv/bin/python -B Server/ops/playtest.py road_check_01 --loopback --clients 2 --party 1 --render 2 --report --road-test --skin sol --timeout 430 --port 24311 --seed 8179
```

One client drops spare ammo, then a rifle. The host checks the variant, tier, loaded rounds and remaining reserve after collection. Both clients check the impact and launch. Look in `Saved/QA/LiveGame/road_check_01/` for the per-client logs, screenshots and report. The test requires a loopback relay and disposable profiles and is excluded from Shipping builds.

To repeat the two-squad report test with fresh fixture tags, use `Server/ops/playtest.py` and a Development app. It compares the counters on every client and checks both captured results screens for a fully visible primary button. The first two clients render at 2100 × 900 and 1600 × 900.

```sh
app=Saved/Tests/Candidates/Development/PromptKnight.app
.venv/bin/python Server/ops/playtest.py squads_report01 --app "$app" --clients 8 --party 4 --report --render 2 --wide
```

For mixed-platform QA, point `STAGE` at the absolute path ending in `Saved/Development/Linux` on the trusted Linux builder. The SSH alias `sabin` needs an existing host key. Adjust `--linux-cpus` to the reserved cores. The headless client runs in Bubblewrap with a read-only stage and a temporary home. SSH feeds one disposable game session on standard input. The test revokes sessions on exit. Run one match at a time because the fixtures are shared.

```sh
.venv/bin/python Server/ops/playtest.py linux_guest01 --app "$app" --clients 2 --party 2 --medic --report --render 2 --wide --linux-stage "$STAGE" --linux-client 1
.venv/bin/python Server/ops/playtest.py linux_leader01 --app "$app" --clients 2 --party 2 --medic --report --render 2 --wide --linux-stage "$STAGE" --linux-client 0
```

To put three platforms in one private squad, use one index per remote build. The remaining clients run locally. Use separate CPU lists for the two headless clients.

```sh
.venv/bin/python Server/ops/playtest.py crew_mixed01 --app "$app" \
  --clients 4 --party 4 --render 1 --report --wide \
  --windows-stage "$WINDOWS_STAGE" --windows-client 1 --windows-cpus 12-15 \
  --linux-stage "$LINUX_STAGE" --linux-client 2 --linux-cpus 8-11
```

For a separate frame-time run, add `--timing`. The test keeps the same match and result checks, skips screenshots, and checks the local log for all three match phases. A screenshot can block rendering for hundreds of milliseconds. Use `--timing --insights` only for a diagnostic run. Keep the resulting Unreal traces and raw logs private.

For timing comparisons, `--travel reload` opens a fresh host map while keeping the packaged art. `--travel cold` also discards the art on the rendered Mac. The normal path starts a listen server in a fresh lobby after validating the reserved seat. A lobby that has hosted a previous round opens a new map. Guests always join the server map. On a rendered Mac guest, add `--immediate-sites` to compare a single burst of incoming scenery with the usual batches. Each run still goes through the relay. [Compare the host and guest traces](Performance.md#multiplayer).

The Linux and Windows Development build scripts take an exclusive `flock` on the game directory. The remote test clients hold a shared lock for as long as they read the staged game. Exit 75 means the stage is busy. Finish the current run before retrying. On a builder with a standalone copy of `Tools/Windows/build.sh`, update that copy along with the relay helpers.

The following tests run on a single Mac.

```sh
.venv/bin/python Server/ops/playtest.py crew_check01 --app Builds/Development/PromptKnight.app --clients 8 --party 4 --first-party-lead 9 --render 1 --fast-return
.venv/bin/python Server/ops/playtest.py rescue_check01 --app Builds/Development/PromptKnight.app --clients 2 --party 2 --render 2 --medic
.venv/bin/python Server/ops/playtest.py finish_check01 --app Builds/Development/PromptKnight.app --clients 4 --party 2 --render 2 --closing --wide --first-party-lead 7 --seed 8178
.venv/bin/python Server/ops/playtest.py finish_check02 --app Builds/Development/PromptKnight.app --clients 4 --party 2 --render 2 --closing --wide --first-party-lead 7 --seed 8179
```

Each `--closing` run checks the development seed and the cue Unreal reports playing. Even seeds use take A and odd seeds use take B. Shipping builds choose a random match seed.

To check the audio itself, keep the private 48 kHz stereo source loops under `Saved/AudioSource`. The [audio test](../Tools/Sound/check_duel.py) locates the host recording by its checksum and looks for each waveform across consecutive seconds. It rejects silence, the wrong take and overlapping alternates. The offline mixer can render faster than the game clock. Use its offsets to find the transition in the WAV.

```sh
.venv/bin/python Tools/Sound/check_duel.py Saved/QA/LiveGame/finish_check01 Saved/QA/LiveGame/finish_check02
```

### Moving platforms and loot

Run from the project root with the editor target built. The host places both players at the workshop, the cable and the carriage in turn. Only the guest uses the shutter, zipline, lid and loot. The server and client must also observe a closed case blocking a walk and the same rider stepping onto the lower open case and off again.

```sh
.venv/bin/python Tools/check_salvage.py transit_local --transit --render
.venv/bin/python Tools/check_salvage.py transit_55 --transit --render --lag --delay 55
.venv/bin/python Tools/check_salvage.py transit_135 --transit --render --lag --delay 135 --hitch
.venv/bin/python Tools/Network/transit.py transit_local transit_55 transit_135 --out Saved/Transit.json
```

Each run uses separate profiles and a loopback listen host. The two lagged runs impose 15 ms of variance and 2% loss. The 135 ms run adds two long frames. The largest single-frame movement of the guest capsule relative to the moving car while riding still was 3.86 mm. The capsule stays upright on a grade, which is why the total offset from the boarding mark can be larger. The test samples the local body and the authoritative collision shape after all actors move.

### Testing cars under latency

The [driving test](../Tools/Network/driving.py) measures how much the displayed car moves beyond the distance implied by its wheels. The result estimates the size of a visible correction. It cannot measure distance to the host's copy of the car. The `long` profile adds 145 ms of delay with 25 ms of variation and 2% packet loss in each direction.

The [crew test](../Tools/check_crew.py) runs four clients for the shared ride. On a memory-constrained Mac, use `--ride-views --ride-cameras 0 1` in one run, then `--ride-views --ride-cameras 2 3` with a fresh tag. All four clients still play in each run. Only the specified cameras render. The indices refer to clients, so a passenger may ride in a different seat in the next run. For simultaneous coverage, replace `--ride-cameras` and its indices with `--render-host --render-guests`.

The crew test needs the private QA character fixtures. Its local receipts include player and skin identifiers. Keep those under `Saved` and share only aggregate measurements.
