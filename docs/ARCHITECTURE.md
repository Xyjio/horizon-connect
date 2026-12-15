# How Horizon Connect works

Forza Horizon 2's online play needed Xbox Live (sign-in, profiles, the multiplayer session directory, QoS,
party) and Turn 10's game servers (web services, plus a dedicated NerdCore server that relayed every player's
cars). Horizon Connect answers all of that on the players' own PCs. There is no central server: the host's PC
runs the session's relay (Turn 10's NerdCore server) while the host plays, and the others connect to it directly
through the host's playit.gg tunnel.

## The pieces

| Where | What | Source |
|---|---|---|
| every player | `HorizonConnect.dll` – an Extra Options plugin inside the game process | `plugin/` |
| every player | the local server: web services on `127.0.0.1:5101` (TCP) and a relay on the same port (UDP) | `server/` |
| the host | the playit.gg agent: a UDP tunnel from the internet to the host's relay | shipped `playitd.exe` |

```
 game ── web (WinHTTP / IXMLHTTPRequest2) ─► the DLL ─► http://127.0.0.1:5101   (fh2srv.py, own PC)
 game ── UDP (NerdCore) ─────────────────────────────► relay of the server you joined
                                                        own PC: 127.0.0.1:5101
                                                        a friend: <tunnel>.ply.gg:<port> ─► their relay
```

## plugin/ (HorizonConnect.dll)

- `horizonconnect.c` – start-up, settings (`HorizonConnect.ini`), the per-player identity, import hooks (WinHTTP, Winsock, WinRT
  activation), the Azimuth version table.
- `xhr.c` – the game's web requests (IXMLHTTPRequest2) go over WinHTTP to the local server, with the original
  host in `X-Horizon-Host`.
- `streams.c` – a working Windows.Storage.Streams DataWriter (Azimuth's loses the bodies of the replies).
- `qos.c`, `assoc.c`, `party.c` – stand-ins for Windows.Xbox.Networking and Multiplayer.Party answers Azimuth
  gives offline (QoS measurements, secure device association, party registration).
- `patches.c` – the player id (Azimuth's XboxUserId) and two waits at the free roam start (the weather object and the
  traffic manager's pending flag; `[net] SkipWeatherWait` / `SkipTrafficWait`, kept as a safety net now that the
  relay sends both). `[net] TrafficOwnership` (on, from FH2MP) lets a console ask for every traffic car it hits;
  `[net] OnlineClock` (off) and `[test] RemoteAI` (off) are experiments (time of day; network cars not following
  the network in races). It also keeps the session leader's hint ("You are the president ...") from being
  shown (`[online] ShowLeaderHint=0`): with no server to take it away it stayed all session, and showing it listed
  the new leader twice in the online player list. It turns the game's Game DVR clips off (the game's own
  `disableGameDVR` check is made to always skip): Azimuth can't activate `ApplicationClipCapture` and would stop
  the game.
- `guards.c` – crash guards ported from FH2MP (`[guards] Enabled`): each checks the game's code first and sends a
  function (or one instruction) through a small stub in a code page just below the game image.
  RemotePrediction (1409224DD: a network car whose player has no user in the session gets a stand-in user that says
  no), GameplayLog (1409C88E0: an event for a user with no log record is left out), TorqueScale (14105E530: a missing
  upgrade rowset is read as empty), TorqueLoad (140FCFE70: a car whose engine, camshaft, torque curve, drivetrain,
  body, clutch or tyre compound records are missing or unusable goes down the game's own unavailable-car path and
  shows as its stand-in car; a car pack car whose tyre compound has no `List_TireCompound` row crashed at
  1412E26DD before 1.4.0). Test switches
  `TestForce` / `TestRejectCar` trigger the guards' other path on purpose.
- `online.c` – starts the local server (hidden, ends with the game), sets up and runs the playit agent,
  decides where the game's UDP goes (`online_set_join`), asks GitHub for the newest release (`CheckUpdates`),
  runs `update.py` / `restart.py` from the Update tile, and notices a playit agent deleted on playit.gg
  (`InvalidAgentKey`).
- `menu.c` – the HORIZON CONNECT pages in the pause menu: native pages of the game (a VideoOptions page with its own
  XAML, laid out as rows or as tiles in the game's own tile styles), the server tiles with status pings (`FH2O?`:
  players and names in each session), My server (hosting), adding a server; joining fires the pause menu's own
  `online_private_freeroam` or `online_private_roadtrip` transition. The game's online tiles (Social: free roam and
  Road Trip, public and private) open the server tiles instead: the function every pause tile calls to fire its
  transition (141422F10) starts with a jump to the plugin's, which passes everything else on. Before joining a Road
  Trip it sends the server the number of cars per class in the player's garage (`FH2C!`, from the game's
  `Profile0_Career_Garage`). The first time the server list opens after an update a guide to click through shows
  how the menu works (`[menu] IntroSeen`). The saved servers (at most 12) are on a page of their own, a grid of
  small tiles (6 × 2): the list's items host is a `WrapPanel`, as in the game's own grid lists; `hook_video_button`
  passes on only moves to the next tile, so the game's focus and the plugin's count can't part.
- `report.c` – crash reports. `crash_handler` (vectored) logs exceptions with their stack (at most 20, the same
  address at most twice, so another mod's caught exceptions can't use them all up); an unhandled-exception filter
  (kept on top, chaining to whatever was set after it) writes `CRASH:` with the registers and stack just before the
  process goes. At the
  next start a log with `CRASH:`, or one that ends with an exception, counts as a crash: a popup asks whether to
  send the log (and on the host the end of that run's server log; IP addresses masked) to
  `tools/report-worker`, a Cloudflare Worker that passes it on to the developer's Discord forum channel, one post
  per kind of crash. Closing the game (the window's X, Azimuth's overlay) ends the process without the plugin
  hearing of it, so a missing last line can't be the sign.
- `trace.c`, `input.c`, `json.c`, `proxy.c` – debugging aids (breakpoint traces, scripted controller input,
  JSON and WinRT call logging).

## server/

- `fh2srv.py` – HTTP stand-ins: Xbox Live (profiles, presence, session directory, QoS servers, game server
  allocation) and Forza's LSP services. The LSP message formats are read from the player's game executable with
  `pefile` (`xls.py`), so nothing of the game is copied into this project.
- `relay.py` – the NerdCore relay (formats in `nerd.py`): answers each console's connection, owns the lobby's
  SessionHost object (an invite-only session), forwards every object, car update, collision and repair to the
  other players (numbering object updates per receiver) and replays the history to players who join later. It
  chooses the session leader - the host when they join, else whoever has been in the session longest - and sets
  it in each player's PlayerData (`IsLeader`). It owns the session's WeatherSynced object: the first console's
  FullWeather sets it, later Atmosphere / Precipitation requests keep it moving. The time of day online is the
  server clock (48 game seconds per real second), so the clock starts at `--start-hour` (10:00). It also answers `FH2O?` with `FH2O!{"players": n, "max": m}` for the server list
  and `FH2N?` with the players' gamertags (`FH2N!{xuid: name}`, from each PlayerData), which every player's
  fh2srv asks when the game wants another player's profile (the DLL sends the relay's address in
  `X-Horizon-Relay`). Its packets hold at most 8 messages and 1200 bytes (the game reads no more; a joiner's world
  in bigger packets was lost before 1.2.3). Its sequenced packets are kept until the console acks them and sent again after 0.4 s; a
  packet it can't read is skipped; only an FH2 OpenConnection gets a player slot. It listens on 127.0.0.1 (the
  host's console and the playit agent) unless `--game-host ::` (`[online] OpenToLan=1`).
- Events (races), also in `relay.py` (`event_tick`), as Turn 10's server ran them: the leader's console asks for
  ownership of the lobby's GameOptions and sets the event up; the relay passes its GameOptions on to the others
  (whose consoles made their own copy, kept under handle flags 1, 0). The leader's MsgRequestRace makes the
  SessionHost race ready with a countdown and goes on to the others (their join prompt). Who is ready when the
  countdown ends takes part (ConsoleSynced ParticipatingInRace, also set on the others' copies); when all have
  loaded the participants' cars, MsgStartingGrid; when all are render ready, MsgStartRace a few seconds ahead,
  then SessionHost InRace. Lobby event messages start with the handle of the SessionHost. Scores
  (MsgInProgressScoreUpdate, MsgLapScore, MsgScoreKeyframe) go to the others with the player handle translated;
  after the last finisher (or 30 s after the first) InRace goes off, which ends the results screen. A player who
  says it is no longer ready drops out. A participant that hasn't loaded the cars 20 s after the last of the others
  (35 s at the earliest, 60 s when nobody has) is taken out (ParticipatingInRace off: back to free roam), as FH2MP
  does; the race scene gets up to 240 s after the grid. Every GameOptions update is kept, so a console that comes into the session later gets the whole
  setup with its first one; a console that comes during the countdown gets the join prompt.
- Tag modes (King, Infected; `tag_*` in `relay.py`, rules from FH2MP): `gameopts.py` merges the leader's
  GameOptions updates and tells a tag event from its values (Infected by its header, King otherwise - confirmed or
  corrected by the first hit) and reads the time limit. 1.5 s after the grid the server picks the first It car(s)
  (King: one per six players) and sends MsgTagBuckets (37: twelve car handles as each receiver knows them, then
  their buckets, 0 / 1 = It) - again a few times and every 3 s. A console that sees an It car touch another sends
  MsgTagCollision (36: both cars, their buckets before and after); the server takes it if it matches what it has
  and sends the new buckets. The event ends at the time limit, or for Infected when everyone is It. The owner of the
  lobby's GameOptions counts its updates anew after every grant.
- Traffic (`traffic.py`, ported from FH2MP's traffic manager, GPL-3.0): at SessionEntryFinalised a console joins
  the traffic (LoadCarModel for the 17 TrafficCars of the game's database `gamedbRC.slt`, AllModelIdsSent,
  TrafficLimit 18, then InitialJoinComplete once its CarModelLoaded reports have settled). The consoles ask for
  traffic (ServerTrafficMessage 71: RequestTraffic, TrafficSpawned, RequestDespawn, CanTakeOwnership,
  RequestOwnership ...); the relay grants spawns, keeps every car's owner and its latest state (FullSync,
  RouteProgress, FullRoute, Stationary: 16/17/73/74 in, 18/19/75/76 out), hands each car to the consoles near it
  (AddTraffic with the state in one packet) and its ownership to the one nearest or the one that hit it
  (ClientTrafficMessage 72: TakeOwnership / DropOwnership), rebalancing every 0.2 s. A console's messages count once
  (it sends them again until acked). Event participants have traffic of their own (universe 1). The DLL's
  `[net] TrafficOwnership` patch lets a console ask for every traffic car it hits.
- After a racer's finish (its MsgScoreKeyframe) its car goes to the others in another universe (17, FH2MP's phasing
  of a car across an event boundary), so they don't draw it on the results and rewards screens; shown again when
  its console clears RenderReady (back in free roam), at the next event, or after 5 minutes.
- Road Trips (`roadtrip.py`, ported from FH2MP's road trip, GPL-3.0). The game port serves two sessions side by
  side, each a `Relay` of its own: the free roam and a Road Trip. `relay.Hub` routes each console by the lobby type
  in its OpenConnection (1 Road Trip, 2 free roam); a console that switches comes with a new OpenConnection from the
  same address and leaves the other session. In the Road Trip session the server runs Turn 10's loop: it owns
  RoadTripSynced (router 9: location, completed events, next event, State, StateEndTime) and updates each console's
  own RoadTripEventSelection (the vote screen: three locations from the game database's `AnthemOnlineEvents`, four
  events each, a car class each, the votes). Vote (MsgVoteForTrack 47; it closes early once every console in the
  session voted and nobody is on the way in) → car select → ConfigureGameOptionsForRoadTripEvent (50) to the
  console that has been in the session longest, which writes the event into the lobby's GameOptions and answers
  51 → drive (time by distance; over when everyone's RoadTripPlayerSynced says ArrivedAtDestination) → prepare
  (everyone ready) → the event, run by the same `event_tick` as a free roam race → FinaliseEvent → the next of the
  four events, then a new vote. The classes are drawn once per vote from the garages of everyone on the server and
  everyone who sent theirs in the last minutes (`FH2C!`): classes every player has a car in. The host's game writes
  3 laps into every event; `RoadTrip.fix_laps` writes the event's own `NumLaps` with the laps end condition into
  each GameOptions update and sends the change to the host's console too (FH2MP `rtFixLaps`). `FH2O!` also says
  who is on the Road Trip and where it is (`roadtrip`, `trip`, `stage`, `event`). `tools/sim_roadtrip.py` tests
  the loop with simulated consoles.
- `drivatars.py` – work in progress, off: with `server\test-drivatars.txt` (a number) the relay adds the
  single-player Drivatars to a race as players without a console (copies of the leader's player objects, with
  their names and a car of the leader's class). They only follow the leader's car so far.
- `netsim.py` – testing only: with a `netsim.json` next to `relay.py` (`{"delay_ms": 70, "jitter_ms": 50,
  "loss": 0.05}`), packets to and from the tunnel's players are delayed and dropped like on a bad line.
- fh2srv answers only the game's requests (`X-Horizon-Host` and a 127.0.0.1 / localhost Host).
- `run_server.py` – starts `fh2srv.py` and keeps its output in `logs\` (at most the newest 30, none older
  than a month, together at most 200 MB; capture lists over 20 MB are rotated, request bodies older than 7 days
  removed). The captures (`captures\requests.jsonl`, request bodies, `udp.jsonl`) are written only with
  `--captures`, which the plugin passes for `[online] Captures=1`.
- `update.py` – installs the newest release from GitHub over the running mod: changed files are swapped in (files
  in use are renamed to `*.update-old`, deleted by the plugin at the next start), `HorizonConnect.ini` keeps the
  player's values and gets new settings added, and a failed swap is undone.
- `restart.py` – waits until the game has closed and starts Azimuth again (`--skip-launcher --game=<title>`).

## Settings

`HorizonConnect.ini` next to the DLL. The shipped one (`package/HorizonConnect.ini`) is all a player needs; `Xuid=auto` and
`LocalAddress=auto` are replaced by the player's own values at the first start; `[xbl] Owner` (a hash of the PC's
MachineGuid) makes a folder copied to another PC get its own id there. The DLL converts the file to UTF-16 once, so
names in any script survive `WritePrivateProfileString`.
