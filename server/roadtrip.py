"""Online Road Trips: the server's side of the game's Road Trip session (ported from FH2MP, GPL-3.0,
https://github.com/Charelene/FH2MP, native/internal/game/roadtrip.go and netv2.go).

A Road Trip is a session of its own (lobby type 1; relay.py runs it next to the free roam session, the hub routes
each console by the lobby type in its OpenConnection). The server runs its loop, as Turn 10's server did:

  vote (60 s; 10 s once everyone voted) -> car select (30 s; 3 s once everyone picked) -> drive to the event
  -> prepare (everyone ready, or 2 min) -> the event (the relay's own event flow) -> finalise -> the next event of
  the destination (4 each) -> after the fourth, a new vote.

The server's objects for it (router 9): RoadTripSynced (object 0, type 0, made by the server, 4-bit var index):
0 CurrentLocationId u32, 1 CompletedEventCount 3 bits, 2 EventRaceId u32, 3 NextRaceId u32, 4-7 rewards (unused),
8 State 4 bits, 9 StateEndTime u32 (server ms). The vote screen's data, RoadTripEventSelection (object 0 under
handle flags 1, 0 - each console makes it itself, like the lobby's GameOptions; 7-bit var index): var 0 the three
location ids, then twice (vars from 1 and from 31) per location b: 4 x (event id u32, minimum players 4 bits),
class 3 bits, votes 5 bits. Each console makes a RoadTripPlayerSynced (type 2; 3-bit var index: 0 State 4 bits,
1 CompletedEventCount u32, 2 XPOnDestinationJoin u32) - passed on like its other objects; its State says where
its game is in the loop (6 ArrivedAtDestination: it reached the event).

Messages: MsgVoteForTrack (47: lobby handle, u32 location index 0-2), ConfigureGameOptionsForRoadTripEvent
(50, server -> the "host" console, which then writes the event into the lobby's GameOptions: u32 event, u32 1),
ConfiguredGameOptionsForRoadTripEvent (51: u32, u16; its answer), SelectedNextRoadTripEvent (49: 1 bit).

The events of a vote come from the game's own table (AnthemOnlineEvents in Mount\\media\\stripped\\gamedbRC.slt,
read at run time - no game file is shipped): three locations with four events each, and a car class per location.
"""

import math
import os
import random
import sqlite3
import time

import gameopts
import nerd

ROUTER = 9
SYNCED_ID, SYNCED_TYPE = 0, 0
PLAYER_TYPE = 2
VAR_BITS, ES_VAR_BITS, PLAYER_VAR_BITS = 4, 7, 3
MSG_VOTE, MSG_SELECTED_NEXT, MSG_CONFIGURE, MSG_CONFIGURED = 47, 49, 50, 51
LOBBY_TYPE = 1                          # OpenConnection's lobby type for a Road Trip (2 free roam, 3 car meet)

# RoadTripServerState
INITIALISING, VOTE, CAR_SELECT, STATE3, DRIVE, ARRIVED, PREPARE, IN_EVENT, FINALISE = range(9)
STATE_NAMES = ['Initialising', 'DestinationVote', 'CarSelect', 'State3', 'DriveToEvent', 'ArrivedAtDestination',
               'PrepareForEvent', 'InEvent', 'FinaliseEvent']

# RoadTripSynced vars: name -> (index, bits)
VARS = {'CurrentLocationId': (0, 32), 'CompletedEventCount': (1, 3), 'EventRaceId': (2, 32), 'NextRaceId': (3, 32),
        'MinimumDriveToDestinationReward': (4, 14), 'MaximumDriveToDestinationReward': (5, 14),
        'MaximumDriveToDestinationRewardEarntBefore': (6, 32), 'DecreaseXPEnabled': (7, 1), 'State': (8, 4),
        'StateEndTime': (9, 32)}

# Timing (ms), as FH2MP has it
VOTE_MS, ALL_VOTED_MS, CAR_SELECT_MS, ALL_PICKED_MS = 60_000, 10_000, 30_000, 3_000
PREPARE_MS, FINALISE_MS, FIRST_ARRIVED_MS = 120_000, 240_000, 30_000
DRIVE_MS, DRIVE_MIN_MS, DRIVE_MAX_MS = 180_000, 150_000, 600_000
DRIVE_SPEED, DRIVE_DETOUR, DRIVE_SLACK_S, REGION_LEG_M = 20.0, 1.5, 45.0, 3500.0
GARAGE_RECENT_S = 180.0                 # a garage sent this recently counts for the classes (the player is joining)
JOINING_S = 20.0                        # a garage sent this recently by someone not on the trip yet: on the way in
INIT_S = 3.0                            # a console gets the trip's state this long after it connected
CONFIGURE_WAIT_S = 5.0                  # beyond car select: how long the host console may take to configure
NEXT_DRIVE_AFTER_S, NEXT_CONFIGURE_S = 6.0, 12.0
DRIVE_WAIT_S = 180.0                    # after the first event: how long to wait for every console to be driving
EVENTS_PER_LOCATION = 4
TAG_MODES = {25, 26}                    # RaceModes King and Infection: their options are left as they are
EXCLUDED_LOCATIONS = {9}                # FH2MP leaves location 9 out of the vote
# Each location's hub (x, z) in metres, for the time a drive gets (FH2MP rtHubXZ); the festival is at 0, 0.
HUB_XZ = {3: (-3532.0, -2308.0), 4: (-821.0, -6061.0), 5: (2241.0, -3100.0), 6: (9941.0, -7896.0),
          7: (8831.0, -3573.0), 8: (5111.0, -3528.0)}
FESTIVAL_XZ = (0.0, 0.0)


def find_gamedb(game_exe):
    r"""The game's database (Mount\media\stripped\gamedbRC.slt), or None."""
    if not game_exe:
        return None
    mount = os.path.dirname(game_exe)
    for sub in (('media', 'stripped'), ('mediapc', 'stripped'), ('media',), ('mediapc',)):
        p = os.path.join(mount, *sub, 'gamedbRC.slt')
        if os.path.isfile(p):
            return p
    return None


def _db(path):
    return sqlite3.connect('file:' + path.replace('\\', '/') + '?mode=ro&immutable=1', uri=True)


def pick_classes(garages, rng=random):
    """Three car classes (0 D ... 5 S2) for a vote's locations: of the classes the most players have a car in,
    as many different ones as there are; `garages` holds each known player's cars per class (FH2C!)."""
    # first: how many players have a car of the class; then: how many cars the one with the fewest has
    score = [(sum(1 for g in garages if len(g) > c and g[c] > 0),
              min((g[c] if len(g) > c else 0) for g in garages) if garages else 0) for c in range(6)]
    best = max(s[0] for s in score) if garages else 0
    good = [c for c in range(6) if score[c][0] == best]
    if len(good) > 3:                       # more than enough: the ones where everyone has the most choice
        good.sort(key=lambda c: -score[c][1])
        cut = score[good[2]][1]
        good = [c for c in good if score[c][1] >= cut]
    if len(good) >= 3:
        return rng.sample(good, 3)
    return good + [rng.choice(good) for _ in range(3 - len(good))]


def pick_candidates(gamedb, players, rng=random, garages=()):
    """Three locations with four events each (and a class each) for a vote, from AnthemOnlineEvents: events of a
    Road Trip location whose race mode allows this many players, spread over the race modes as FH2MP does, and
    each on a track of its own where the location has enough (several events share a track and differ only in
    laps: 152 and 153 at location 8 came one after the other on 2026-12-06)."""
    c = _db(gamedb)
    try:
        rows = c.execute('SELECT e.AnthemOnlineEventId, e.RoadTripLocationId, e.RaceModeId, m.MinimumPlayers, e.TrackId '
                         'FROM AnthemOnlineEvents e JOIN RaceModes m ON m.id = e.RaceModeId '
                         'WHERE e.RoadTripLocationId > 0 AND m.MinimumPlayers <= ? AND e.RaceModeId NOT IN (-1)',
                         (max(1, players),)).fetchall()
    finally:
        c.close()
    by_loc, min_players, track = {}, {}, {}
    for ev, loc, mode, minp, trk in rows:
        by_loc.setdefault(loc, {}).setdefault(mode, []).append(ev)
        min_players[ev], track[ev] = minp, trk
    eligible = sorted(l for l, modes in by_loc.items()
                      if l not in EXCLUDED_LOCATIONS and sum(len(v) for v in modes.values()) >= EVENTS_PER_LOCATION)
    if len(eligible) < 3:
        raise ValueError(f'only {len(eligible)} Road Trip locations with events for {players} player(s)')
    locs = rng.sample(eligible, 3)
    events = []
    for loc in locs:
        pools = {m: rng.sample(v, len(v)) for m, v in by_loc[loc].items()}
        picked, tracks, repeat = [], set(), False
        while len(picked) < EVENTS_PER_LOCATION:
            before = len(picked)
            for m in rng.sample(sorted(pools), len(pools)):
                if len(picked) >= EVENTS_PER_LOCATION:
                    break
                fresh = [e for e in pools[m] if repeat or track[e] not in tracks]
                if fresh:
                    e = fresh[-1]
                    pools[m].remove(e)
                    picked.append(e)
                    tracks.add(track[e])
            if len(picked) == before:
                repeat = True        # fewer tracks than events here: a track comes again, but not right after itself
        for i in range(1, len(picked)):
            if track[picked[i]] == track[picked[i - 1]]:
                j = next((k for k in range(len(picked)) if track[picked[k]] != track[picked[i]]
                          and (k == 0 or track[picked[k - 1]] != track[picked[i]])), None)
                if j is not None:
                    picked[i], picked[j] = picked[j], picked[i]
        events.append(picked)
    classes = pick_classes(list(garages), rng)
    mins = [[int(min_players[e]) for e in evs] for evs in events]
    return {'locs': locs, 'events': events, 'classes': classes, 'mins': mins}


def event_info(gamedb, race):
    """(laps, race mode) of an event from AnthemOnlineEvents, or (None, None)."""
    try:
        c = _db(gamedb)
        try:
            row = c.execute('SELECT NumLaps, RaceModeId FROM AnthemOnlineEvents WHERE AnthemOnlineEventId = ?',
                            (race,)).fetchone()
        finally:
            c.close()
    except sqlite3.Error:
        return None, None
    return (max(1, row[0]), row[1]) if row else (None, None)


def drive_ms(frm, to):
    """How long a drive gets: from the last location (None: the festival) to the next one."""
    if frm is not None and frm == to:
        straight = REGION_LEG_M
    else:
        a = HUB_XZ.get(frm) if frm is not None else FESTIVAL_XZ
        b = HUB_XZ.get(to)
        if a is None or b is None:
            return DRIVE_MS
        straight = max(math.hypot(a[0] - b[0], a[1] - b[1]), REGION_LEG_M)
    ms = int((straight * DRIVE_DETOUR / DRIVE_SPEED + DRIVE_SLACK_S) * 1000)
    return min(max(ms, DRIVE_MIN_MS), DRIVE_MAX_MS)


# ---- messages ---------------------------------------------------------------------------------------------------

def synced_vars(**values):
    w = nerd.BitWriter()
    for name, value in values.items():
        index, bits = VARS[name]
        w.bits(index, VAR_BITS).bits(int(value) & ((1 << bits) - 1), bits)
    return w


def selection_vars(cand, votes):
    w = nerd.BitWriter().bits(0, ES_VAR_BITS)
    for loc in cand['locs']:
        w.bits(loc & 0xFFFFFFFF, 32)
    for first in (1, 31):
        for b in range(3):
            base = first + 10 * b
            for k in range(EVENTS_PER_LOCATION):
                w.bits(base + 2 * k, ES_VAR_BITS).bits(cand['events'][b][k] & 0xFFFFFFFF, 32)
                w.bits(base + 2 * k + 1, ES_VAR_BITS).bits(cand['mins'][b][k] & 15, 4)
            w.bits(base + 8, ES_VAR_BITS).bits(cand['classes'][b] & 7, 3)
            w.bits(base + 9, ES_VAR_BITS).bits(votes[b] & 31, 5)
    return w


def vote_vars(votes):
    w = nerd.BitWriter()
    for first in (1, 31):
        for b in range(3):
            w.bits(first + 10 * b + 9, ES_VAR_BITS).bits(votes[b] & 31, 5)
    return w


def configure(race):
    return nerd.BitWriter().bits(MSG_CONFIGURE, 7).bits(race & 0xFFFFFFFF, 32).bits(1, 32)


def read_player_state(payload):
    """The State a console's RoadTripPlayerSynced update sets, or None."""
    r = nerd.BitReader(bytes(payload.buf))
    state = None
    try:
        while r.pos + PLAYER_VAR_BITS <= payload.pos:
            var = r.bits(PLAYER_VAR_BITS)
            if var == 0:
                state = r.bits(4)
            else:
                r.bits(32)
    except Exception:
        pass
    return state


class RoadTrip:
    """The Road Trip loop of one session. `relay` is the session's Relay (kind 'roadtrip')."""

    def __init__(self, relay, gamedb):
        self.r, self.gamedb = relay, gamedb
        self.state, self.end_ms = INITIALISING, 0
        self.cand, self.votes, self.winner, self.idx = None, {}, -1, 0
        self.pick_players = 0
        self.picked = set()
        self.configured, self.cfg_deadline = False, 0.0
        self.pending_drive, self.drive_not_before = False, 0.0
        self.drive_wait, self.drive_ready_at, self.drive_deadline, self.drive_ms = False, 0.0, 0.0, DRIVE_MS
        self.last_race = self.last_loc = None

    # ---- helpers

    def log(self, text):
        print(f'{time.strftime("%H:%M:%S")} road trip: {text}', flush=True)

    def started(self):
        return [p for p in self.r.peers.values() if p.synced and getattr(p, 'rt_started', False)]

    def race(self):
        return self.cand['events'][self.winner][self.idx]

    def counts(self):
        c = [0, 0, 0]
        for i in self.votes.values():
            if 0 <= i < 3:
                c[i] += 1
        return c

    def send_synced(self, p, **values):
        m = self.r.server_object(p, 8, ROUTER, SYNCED_ID, synced_vars(**values))
        if m is not None:
            self.r.send_all(p, [m])

    def broadcast(self, **values):
        for p in self.started():
            self.send_synced(p, **values)

    def send_selection(self, p, payload):
        """An update of `p`'s own RoadTripEventSelection (handle flags 1, 0; numbered from 0)."""
        p.es_seq = getattr(p, 'es_seq', -1) + 1
        self.r.send_all(p, [nerd.object_msg(8, ROUTER, 0, p.es_seq % 255, payload, console_made=True)])

    def new_candidates(self, players):
        if not self.gamedb:
            self.cand = None
            self.log('the game database (gamedbRC.slt) was not found: no events to vote for')
            return
        self.cand = pick_candidates(self.gamedb, players, garages=self.garages())
        self.pick_players = players
        self.log(f'vote: locations {self.cand["locs"]}, events {self.cand["events"]}, classes {self.cand["classes"]} '
                 f'(garages known: {len(self.garages())}/{players})')

    def garages(self):
        """Cars per class of everyone likely to come along: the players on this server (Road Trip and free roam) and
        those who sent their garage in the last few minutes (they are joining). The classes are drawn from these
        once per vote: the game reads a vote's classes when it shows the vote and doesn't take later changes
        (2026-12-04: the host kept seeing the first draw while the second player saw the redrawn classes)."""
        hub = getattr(self.r, 'hub', None)
        known = getattr(self.r, 'garages', {})
        if hub is None:
            return [known[str(p.user)] for p in self.r.peers.values() if p.synced and str(p.user) in known]
        ids = {str(p.user) for w in hub.worlds.values() for p in w.peers.values() if not p.is_bot}
        now = time.monotonic()
        ids |= {x for x, at in hub.garage_at.items() if now - at < GARAGE_RECENT_S}
        return [known[x] for x in sorted(ids) if x in known]

    def host_console(self):
        """The console that configures the events (the one in the session longest)."""
        ps = self.started()
        return min(ps, key=lambda p: p.joined) if ps else None

    # ---- the loop

    def tick(self):
        now, ms = time.monotonic(), self.r.now()
        connected = [p for p in self.r.peers.values() if p.synced]
        for p in connected:
            if getattr(p, 'rt_started', False) or now - p.synced_at < INIT_S:
                continue
            p.rt_started = True
            if self.state == INITIALISING:
                self.new_candidates(len(connected))
                self.votes, self.winner = {}, -1
                self.state, self.end_ms = VOTE, ms + VOTE_MS
            elif self.state == VOTE and self.gamedb and not self.votes and len(connected) > self.pick_players \
                    and not any(q is not p for q in self.started()):
                self.new_candidates(len(connected))     # nobody has seen the vote yet: draw it for more players
            if p is self.host_console() and p.player_id is not None:
                # FH2MP: PlayerData var 1 (8-bit index) = 1 on the trip's host console (LobbyPlayer PlayerHost)
                self.r.send_all(p, [self.r.server_var(p, nerd.PLAYER_ROUTER, p.player_id,
                                                      nerd.BitWriter().bits(1, 8).bits(1, 1))])
            if self.cand:
                self.send_selection(p, selection_vars(self.cand, self.counts()))
            values = dict(State=self.state, StateEndTime=self.end_ms)
            late = self.state in (PREPARE, IN_EVENT, FINALISE) and self.winner >= 0
            if late:
                # The event is already set up or running without this console. Told InEvent, it fast-travels to
                # the event and waits there for good ("Fast travel to destination", 2026-12-06). Driving to the
                # destination instead, it is in free roam there and joins the next event with the others.
                values = dict(State=DRIVE, StateEndTime=0, CompletedEventCount=self.idx)
            if self.winner >= 0:
                values.update(CurrentLocationId=self.cand['locs'][self.winner], NextRaceId=self.race())
            self.send_synced(p, **values)
            self.log(f'{self.r.who(p)} gets the trip: State {STATE_NAMES[self.state]}'
                     + (' (came during the event: told to drive to the destination, joins the next one)' if late else ''))
        if self.drive_wait and self.state == DRIVE:
            ps = self.started()
            if not self.drive_ready_at and ps and all(getattr(p, 'rt_pstate', 0) == DRIVE for p in ps):
                self.drive_ready_at = now + 1.5
            if (self.drive_ready_at and now >= self.drive_ready_at) or now >= self.drive_deadline:
                self.drive_wait = False
                self.end_ms = ms + self.drive_ms
                self.broadcast(StateEndTime=self.end_ms)
                self.log('everyone is driving: the drive countdown starts')
        if self.pending_drive and now >= self.drive_not_before and (self.configured or now >= self.cfg_deadline):
            self.pending_drive = False
            self.start_drive()
        if self.state == VOTE:
            self.check_all_voted()
        if self.end_ms and ms >= self.end_ms:
            if self.state == VOTE:
                self.finish_vote()
            elif self.state == CAR_SELECT:
                if self.configured or now >= self.cfg_deadline:
                    self.start_drive()
            elif self.state == DRIVE:
                self.state, self.end_ms = PREPARE, ms + PREPARE_MS
                self.log('drive over: PrepareForEvent')
                self.broadcast(State=PREPARE, StateEndTime=self.end_ms)
                self.check_ready(False)
            elif self.state == PREPARE:
                self.check_ready(True)

    def vote(self, peer, index):
        if self.state != VOTE or not 0 <= index < 3 or not self.cand:
            return f'(ignored: state {STATE_NAMES[self.state]})'
        self.votes[peer.index] = index
        counts = self.counts()
        for p in self.started():
            self.send_selection(p, vote_vars(counts))
        self.check_all_voted()
        return f'-> location {self.cand["locs"][index]}, tally {counts}'

    def joining(self):
        """Player ids of those on their way into the trip: their garage came in the last few seconds (the menu
        sends it right before it joins), and they aren't in this session yet."""
        hub = getattr(self.r, 'hub', None)
        if hub is None:
            return set()
        here = {str(p.user) for p in self.r.peers.values()}
        now = time.monotonic()
        return {x for x, at in hub.garage_at.items() if now - at < JOINING_S and x not in here}

    def check_all_voted(self):
        """Everyone voted: the vote closes shortly. Everyone means every console in the session (also one that
        hasn't got the vote yet) and nobody on the way in: on 2026-12-04 the host voted a second before the other
        player's game got the vote, and the vote closed before that player could vote."""
        if self.state != VOTE or not self.votes or self.end_ms <= self.r.now() + ALL_VOTED_MS:
            return
        voters = [p for p in self.r.peers.values() if not p.is_bot]
        if not voters or any(p.index not in self.votes for p in voters) or self.joining():
            return
        self.end_ms = self.r.now() + ALL_VOTED_MS
        self.broadcast(StateEndTime=self.end_ms)
        self.log('everybody voted: the vote closes shortly')

    def finish_vote(self):
        if not self.cand:
            self.end_ms = self.r.now() + VOTE_MS       # nothing to vote for (no game database)
            return
        counts = self.counts()
        self.winner = counts.index(max(counts))
        self.state, self.end_ms, self.idx = CAR_SELECT, self.r.now() + CAR_SELECT_MS, 0
        self.picked = set()
        loc = self.cand['locs'][self.winner]
        self.log(f'vote closed {counts}: location {loc} wins (class {self.cand["classes"][self.winner]}); CarSelect')
        self.broadcast(CurrentLocationId=loc, NextRaceId=self.race(), State=CAR_SELECT, StateEndTime=self.end_ms)
        self.send_configure()

    def car_picked(self, peer):
        """A console's large PlayerData update during car select: it picked its car."""
        if self.state != CAR_SELECT or peer.index in self.picked:
            return
        self.picked.add(peer.index)
        ps = self.started()
        if ps and all(p.index in self.picked for p in ps):
            self.end_ms = min(self.end_ms, self.r.now() + ALL_PICKED_MS)
            self.broadcast(StateEndTime=self.end_ms)
            self.log('everybody picked a car: car select ends shortly')

    def send_configure(self):
        race = self.race()
        self.configured = False
        self.cfg_deadline = time.monotonic() + CAR_SELECT_MS / 1000 + CONFIGURE_WAIT_S
        host = self.host_console()
        if host:
            self.r.send_all(host, [configure(race)])
            self.log(f'{self.r.who(host)} configures event {race}')

    def on_configured(self, peer, fields):
        self.configured = True
        return f'{fields[0][2]} {fields[1][2]} -> configured'

    def start_drive(self):
        loc, race = self.cand['locs'][self.winner], self.race()
        self.state = DRIVE
        for p in self.r.peers.values():
            p.rt_pstate = 0
        prev = self.last_race if self.last_race is not None else race
        self.drive_ms = drive_ms(self.last_loc if self.last_race is not None else None, loc)
        self.end_ms = self.r.now() + self.drive_ms
        self.log(f'car select over: DriveToEvent (location {loc}, event {race}, {self.drive_ms // 1000} s)')
        self.r.set_session_host(race_ready=1)
        self.broadcast(CurrentLocationId=loc, CompletedEventCount=self.idx, EventRaceId=prev, NextRaceId=race,
                       State=DRIVE, StateEndTime=0)
        if self.idx == 0:
            self.broadcast(StateEndTime=self.end_ms)
        else:                                     # wait until every console is driving, then count down
            self.end_ms, self.drive_wait, self.drive_ready_at = 0, True, 0.0
            self.drive_deadline = time.monotonic() + DRIVE_WAIT_S

    def player_update(self, peer, payload):
        """A console's RoadTripPlayerSynced: where its game is in the loop."""
        state = read_player_state(payload)
        if state is None:
            return ''
        peer.rt_pstate = state
        note = f'player state {STATE_NAMES[state] if state < len(STATE_NAMES) else state}'
        if self.state == DRIVE:
            ps = self.started()
            arrived = [p for p in ps if getattr(p, 'rt_pstate', 0) >= ARRIVED]
            if ps and len(arrived) == len(ps):
                self.end_ms = self.r.now()
                self.log('everybody arrived: the drive is over')
            elif arrived and self.end_ms > self.r.now() + FIRST_ARRIVED_MS:
                self.end_ms = self.r.now() + FIRST_ARRIVED_MS
                self.broadcast(StateEndTime=self.end_ms)
                self.log(f'first arrival: the others get {FIRST_ARRIVED_MS // 1000} s')
        return note

    def takes_ready(self):
        return self.state in (DRIVE, PREPARE) and not self.r.event_state

    def check_ready(self, force):
        """PrepareForEvent: once everyone is ready (or the time is up) the event starts."""
        ps = self.started()
        ready = [p for p in ps if p.ready]
        if not ready or not (force or len(ready) == len(ps)):
            return
        self.end_ms = 0
        self.log(f'{len(ready)}/{len(ps)} ready: the event starts')
        self.broadcast(StateEndTime=0)
        self.r.roadtrip_event(self.race())

    def in_event(self):
        if self.state != IN_EVENT:
            self.state = IN_EVENT
            self.broadcast(State=IN_EVENT, StateEndTime=0)

    def race_over(self):
        """The race is over (results): FinaliseEvent until every racer's game says so, or 4 minutes."""
        self.last_race, self.last_loc = self.race(), self.cand['locs'][self.winner]
        self.state, self.end_ms = FINALISE, 0
        self.broadcast(CompletedEventCount=min(self.idx + 1, EVENTS_PER_LOCATION), State=FINALISE,
                       StateEndTime=self.r.now() + FINALISE_MS)
        return FINALISE_MS

    def next_event(self):
        """After an event: the next one of the destination, or after its fourth a new vote."""
        if not any(p.synced for p in self.r.peers.values()):
            return                               # everyone left: the trip already starts over (left)
        if self.winner < 0 or self.idx + 1 >= EVENTS_PER_LOCATION or not self.cand:
            self.new_round()
            return
        self.idx += 1
        race = self.race()
        self.log(f'event {self.idx + 1}/{EVENTS_PER_LOCATION} of the destination is {race}')
        self.pending_drive, self.end_ms = True, 0
        self.send_configure()
        self.cfg_deadline = time.monotonic() + NEXT_CONFIGURE_S
        self.drive_not_before = time.monotonic() + NEXT_DRIVE_AFTER_S
        self.broadcast(CompletedEventCount=self.idx, NextRaceId=race)

    def new_round(self):
        connected = [p for p in self.r.peers.values() if p.synced]
        self.new_candidates(len(connected))
        self.votes, self.winner, self.idx, self.pending_drive = {}, -1, 0, False
        self.state, self.end_ms = VOTE, self.r.now() + VOTE_MS
        for p in self.started():
            if self.cand:
                self.send_selection(p, selection_vars(self.cand, self.counts()))
            self.send_synced(p, CompletedEventCount=0, State=VOTE, StateEndTime=self.end_ms)

    def left(self, peer):
        self.votes.pop(peer.index, None)
        self.picked.discard(peer.index)
        if not [p for p in self.r.peers.values() if p is not peer]:
            self.__init__(self.r, self.gamedb)   # the trip is over: the next one starts afresh
            self.log('nobody left: the next trip starts with a new vote')

    def fix_laps(self, payload):
        """The host console fills every Road Trip event's GameOptions with the game's default, 3 laps, circuit or
        sprint (FH2MP rtFixLaps; a sprint's lap counter then reads "n/-"). The event's lap count is in the game
        database (AnthemOnlineEvents.NumLaps, 1 for a sprint): written with the laps end condition into each
        GameOptions update. Returns (the update to pass on, the changed values for the host console) or None when
        nothing changes (no event or database, a tag mode, options that can't be read, or they already say it)."""
        if not self.gamedb or self.winner < 0 or not self.cand:
            return None
        race = self.race()
        laps, mode = event_info(self.gamedb, race)
        if laps is None or mode is None or mode in TAG_MODES:
            return None
        try:
            values = gameopts.fields(payload.pos, payload.val)
        except ValueError as e:
            self.log(f'the options of event {race} can\'t be read to set its {laps} lap(s) ({e}): passed on as they are')
            return None
        want = {gameopts.END_CONDITION_ID: (3, gameopts.END_LAPS), gameopts.NUM_LAPS_ID: (32, laps)}
        # What the host console's options say by now for this event: an update holds only the values that changed,
        # and the console sends back each value we set. Judged by single updates, every echo lacked the other value,
        # so the two were set again and again (2026-12-06, event 156: thousands of updates a second).
        cur = (self.cand, self.winner, self.idx)
        known = getattr(self, 'laps_known', None)
        if known is None or known[0] is not cur[0] or known[1:3] != cur[1:]:
            known = self.laps_known = (*cur, {})
        state = known[3]
        state.update({k: v for k, v in values.items() if k in want})
        changed = {k: v for k, v in want.items() if state.get(k) != v}
        if not changed:
            return None
        said = [str(values[k][1]) if k in values else 'absent' for k in want]
        state.update(changed)
        values.update(changed)
        self.log(f'the options of event {race} said end condition {said[0]} and NumLaps {said[1]}; the game '
                 f'database says {laps} lap(s): set to that with the laps end condition')
        size, val = gameopts.encode(values)
        dsize, dval = gameopts.encode(changed)
        return nerd.BitWriter().bits(val, size), nerd.BitWriter().bits(dval, dsize)

    def laps(self):
        """The current event's lap count from the game's database (None: unknown)."""
        if not self.gamedb or self.winner < 0:
            return None
        return event_info(self.gamedb, self.race())[0]
