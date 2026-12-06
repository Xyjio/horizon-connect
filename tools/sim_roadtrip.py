"""Road Trip test without the game: the host's server (relay.py, both sessions) with simulated consoles.

    python tools/sim_roadtrip.py <path to gamedbRC.slt> [scenario ...]

Each simulated console speaks the game's protocol as the real consoles did in the captures of 2026-12-04: the
handshake, its own objects (PlayerData, car, ConsoleSynced, RoadTripPlayerSynced), acks and resends, the vote,
the car pick, configuring the event (the console the server asks), the drive (DriveToEvent, then
ArrivedAtDestination), Ready, loading, the grid, the race, the finish (MsgScoreKeyframe) and FinaliseEvent. The
timers of the Road Trip and of the events are shortened. Packet loss can be simulated in both directions.

Scenarios (all by default): full, laps, classes, rejoin, roles, loss, parallel, switch, late_vote, all_leave.
Exit code 0 when every scenario passed. The game's own screens are not tested here - only the server.
"""
import os
import random
import socket
import sys
import tempfile
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'server'))
import gameopts    # noqa: E402
import nerd        # noqa: E402
import relay       # noqa: E402
import roadtrip    # noqa: E402

# ---- shorter timers (ms / s) -------------------------------------------------------------------------------------
roadtrip.VOTE_MS, roadtrip.ALL_VOTED_MS, roadtrip.CAR_SELECT_MS, roadtrip.ALL_PICKED_MS = 6000, 1500, 4000, 800
roadtrip.PREPARE_MS, roadtrip.FINALISE_MS, roadtrip.FIRST_ARRIVED_MS = 6000, 5000, 1500
roadtrip.DRIVE_MIN_MS = roadtrip.DRIVE_MAX_MS = 6000
roadtrip.INIT_S, roadtrip.NEXT_DRIVE_AFTER_S, roadtrip.NEXT_CONFIGURE_S = 0.5, 1.0, 3.0
roadtrip.DRIVE_WAIT_S, roadtrip.CONFIGURE_WAIT_S = 4.0, 1.5
relay.Relay.EVENT_START_DELAY_MS = 800
relay.Relay.EVENT_FINISH_WINDOW_MS = 3000
relay.Relay.EVENT_END_DELAY_MS = 500
relay.Relay.EVENT_MAX_RACE_MS = 20000
relay.Relay.EVENT_GATHER_MS = 8000
relay.Relay.EVENT_LOAD_MIN_MS = 5000
relay.Relay.EVENT_LOAD_AFTER_OTHERS_MS = 3000
relay.Relay.EVENT_GRID_MS = 10000
relay.QUIET_DROP_S = 5

STATE = roadtrip.STATE_NAMES
PORTS = iter(range(25300, 25900, 7))


class Console:
    """One simulated game. `plan` says how it plays: which destination it votes for, how long its drive, loading
    and race take, whether it finishes."""

    def __init__(self, port, name, xuid, lobby=1, loss=0.0, vote=0, drive_s=1.0, race_s=1.5, finish=True, garage=None):
        self.port, self.name, self.xuid, self.lobby, self.loss = port, name, xuid, lobby, loss
        self.vote_index, self.drive_s, self.race_s, self.finish = vote, drive_s, race_s, finish
        self.garage = garage
        # packet loss from a fixed seed (SIM_SEED to try others), so a failing run can be repeated
        self.rng = random.Random(f"{os.environ.get('SIM_SEED', '1')}/{name}/{xuid}")
        self.s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.s.bind(('127.0.0.1', 0))
        self.s.settimeout(0.02)
        self.pid, self.acks = 0, nerd.Acks()
        self.unacked = {}                    # our packet id -> (sent at, msgs)
        self.seqs = {}                       # (router, id) -> our last object seq
        self.rt = {}                         # RoadTripSynced vars from the server
        self.es = None                       # the vote screen (classes, locations) as this console got it first
        self.es_updates = 0
        self.gopts, self.gopts_updates, self.granted, self.gopts_seq = {}, [], False, 0
        self.selections = []                 # every full vote screen it got: (locations, classes)
        self.console_vars, self.session = {}, {}
        self.configures, self.grids, self.starts = [], 0, []
        self.echoes = 0                      # GameOptions values sent back to the server (see receive)
        self.history = []                    # (time, what) for the report
        self.errors = []
        self.joined = False
        self.alive = True
        self.my_state = None                 # what our RoadTripPlayerSynced says
        self.voted = self.picked = self.ready_sent = self.loaded_sent = self.rendered = False
        self.race_start = self.finished_at = None
        self.last_ping = 0.0
        self.events_finished = 0
        self.last_event_rt = None

    # ---- the wire

    def raw(self, msgs, seq=True):
        if not msgs:
            return
        body = nerd.concat(*msgs)
        pid = nerd.NO_SEQ
        if seq:
            pid = self.pid
            self.pid += 1
            self.unacked[pid] = (time.monotonic(), list(msgs))
        ack, bits = self.acks.header()
        data = nerd.packet(body, count=len(msgs), pid=pid, ack=ack, ackbits=bits)
        if self.rng.random() >= self.loss:
            self.s.sendto(data, ('127.0.0.1', self.port))

    def send(self, *msgs):
        for i in range(0, len(msgs), 6):
            self.raw(list(msgs[i:i + 6]))

    def resend(self):
        now = time.monotonic()
        for pid, (at, msgs) in list(self.unacked.items()):
            if now - at > 0.3:
                del self.unacked[pid]
                self.raw(msgs)

    def obj(self, msg, router, id, payload, type=None):
        key = (router, id)
        seq = self.seqs[key] = (self.seqs.get(key, -1) + 1) % 255
        idw, tw = nerd.ROUTERS[router]
        w = nerd.BitWriter().bits(msg, 7).bits(router, 4).bits(0, 1).bits(0, 1).bits(id, idw)
        if msg == 7 and tw:
            w.bits(type or 0, tw)
        w.bits(seq, 8).bits(payload.pos, 14)
        return nerd.concat(w, payload) if payload.pos else w

    def note(self, what):
        self.history.append((time.monotonic(), what))

    # ---- what the server sends

    def receive(self):
        while True:
            try:
                data, _ = self.s.recvfrom(65536)
            except (socket.timeout, BlockingIOError):
                return
            except OSError:
                return
            if self.rng.random() < self.loss:
                continue
            p = nerd.parse(data)
            if not p:
                continue
            hdr, r = p
            if hdr['id'] != nerd.NO_SEQ:
                self.acks.add(hdr['id'])
            if hdr['ack'] < 0xFFFE:
                self.unacked.pop(hdr['ack'], None)
                for n in range(1, 33):
                    if hdr['ackbits'] >> (n - 1) & 1:
                        self.unacked.pop((hdr['ack'] - n) & 0xFFFF, None)
            try:
                self.read(hdr, r)
            except Exception as e:
                self.errors.append(f'unreadable packet from the server: {type(e).__name__}: {e}')

    def read(self, hdr, r):
        for _ in range(hdr['count']):
            if r.left() < 7:
                return
            m = r.bits(7)
            if m == 1:
                nerd.read_open_response(r)
                self.opened = True
            elif m == 3:
                r.bits(32)
            elif m == 4:
                r.bits(64)
            elif m == 5:
                r.bits(48)
            elif m == 6:
                r.bits(32)
            elif m in (7, 8):
                self.on_object(m, nerd.read_object(r, m))
            elif m == 9:
                nerd.read_delete(r)
            elif m == 11:
                router = r.bits(4)
                h = nerd.read_handle(r, nerd.ROUTERS[router][0])
                seq = r.bits(8)
                n = r.bits(14)
                r.bits(n)
                if (router, h['id']) == (6, 0):
                    self.granted, self.gopts_seq = True, seq
            elif m == nerd.MSG_STARTING_GRID:
                nerd.read_handle(r, 2)
                n = r.bits(4)
                for _ in range(n):
                    nerd.read_handle(r, 7)
                self.grids += 1
                self.note('grid')
            elif m == nerd.MSG_START_RACE:
                nerd.read_handle(r, 2)
                self.starts.append(r.bits(32))
                self.race_start = time.monotonic()
                self.note('start')
            elif m == nerd.MSG_READY_RESPONSE:
                nerd.read_handle(r, 2)
                r.bits(2)
            elif m == roadtrip.MSG_CONFIGURE:
                self.configures.append(r.bits(32))
                r.bits(32)
            elif m in nerd.MSG_FORMATS:
                nerd.read_fields(r, nerd.MSG_FORMATS[m])
            elif m in (nerd.REQUEST_FULL_WEATHER, nerd.REQUEST_ATMOSPHERE, nerd.REQUEST_PRECIPITATION, 38):
                pass
            elif m == 15:
                nerd.read_car(r)
            else:
                self.errors.append(f'unknown message {m} from the server')
                return

    def on_object(self, m, o):
        if o['router'] == roadtrip.ROUTER and not o['a'] and not o['b'] and o.get('peer') is None:
            rr = nerd.BitReader(bytes(o['payload'].buf))
            while rr.pos + 4 <= o['payload'].pos:
                v = rr.bits(4)
                name, bits = next((k, b) for k, (i, b) in roadtrip.VARS.items() if i == v)
                self.rt[name] = rr.bits(bits)
                if name == 'State':
                    self.note(f'trip {STATE[self.rt[name]]}')
        elif o['router'] == roadtrip.ROUTER and o['a'] and not o['b']:
            self.es_updates += 1
            rr = nerd.BitReader(bytes(o['payload'].buf))
            locs, classes = None, {}
            while rr.pos + 7 <= o['payload'].pos:
                v = rr.bits(7)
                if v == 0:
                    locs = [rr.bits(32) for _ in range(3)]
                    continue
                first = 1 if v < 31 else 31
                b, k = (v - first) // 10, (v - first) % 10
                val = rr.bits(32 if k < 8 and k % 2 == 0 else 4 if k < 8 else 3 if k == 8 else 5)
                if k == 8:
                    classes[b] = val
            if locs is not None:
                sel = (tuple(locs), tuple(classes[b] for b in range(3)))
                self.selections.append(sel)
                self.es = dict(locs=list(sel[0]), classes=list(sel[1]))
        elif o['router'] == 3 and o['a'] and o['b']:
            for k, v in nerd.read_console_vars(o['payload']).items():
                self.console_vars[k] = v
        elif o['router'] == 6 and o['id'] == 0 and o['a'] and not o['b']:
            got = gameopts.fields(o['payload'].pos, o['payload'].val)
            self.gopts.update(got)                                    # the event's options
            self.gopts_updates.append(o['seq'])
            if self.granted:
                # the owner sends back each value it is given, one per update (as the game did on 2026-12-06)
                for vid, (width, v) in sorted(got.items()):
                    self.echoes += 1
                    if self.echoes > 200:
                        break
                    size, val = gameopts.encode({vid: (width, v)})
                    self.gopts_seq = (self.gopts_seq + 1) % 255
                    w = nerd.BitWriter().bits(8, 7).bits(6, 4).bits(1, 1).bits(0, 1).bits(0, 2)
                    w.bits(self.gopts_seq, 8).bits(size, 14)
                    self.send(nerd.concat(w, nerd.BitWriter().bits(val, size)))
        elif o['router'] == 6 and o['id'] == 1 and not o['a']:
            rr = nerd.BitReader(bytes(o['payload'].buf))
            widths = {0: 3, 1: 2, 2: 2, 3: 32, 4: 1, 5: 1, 6: 1, 7: 32, 9: 32, 10: 8, 11: 32, 12: 32}
            while rr.pos + 4 <= o['payload'].pos:
                v = rr.bits(4)
                if v not in widths:
                    break
                self.session[v] = rr.bits(widths[v])

    # ---- playing

    def join(self):
        if self.garage:
            body = '{"%d": %s}' % (self.xuid, list(self.garage))
            self.s.sendto(b'FH2C!' + body.encode(), ('127.0.0.1', self.port))
        self.pid, self.acks, self.unacked, self.seqs = 0, nerd.Acks(), {}, {}
        self.rt, self.es, self.console_vars, self.session = {}, None, {}, {}
        self.voted = self.picked = self.ready_sent = self.loaded_sent = self.rendered = False
        self.my_state, self.alive, self.joined, self.opened = None, True, False, False
        oc = nerd.BitWriter().bits(0, 7).string('6CC152FD').string('Flagship').bits(0, 2).bits(self.xuid, 64)
        oc.bits(self.lobby, 32).bits(0, 32).bits(7, 32)
        self.raw([oc])
        t0 = time.monotonic()
        while time.monotonic() - t0 < 1:
            self.receive()
            if getattr(self, 'opened', False):
                break
            time.sleep(0.01)
        self.raw([nerd.BitWriter().bits(1, 7).bits(0, 2).bits(6, 3).bits(1, 32).bits(7, 32)])
        name = nerd.BitWriter().bits(nerd.PLAYER_NETWORK_NAME, nerd.PLAYER_INDEX_BITS).bits(len(self.name), 5)
        for ch in self.name:
            name.bits(ord(ch), 16)
        name.bits(nerd.PLAYER_XUID, nerd.PLAYER_INDEX_BITS).bits(self.xuid, 64)
        self.send(self.obj(7, 1, 0, name), self.obj(7, 2, 0, nerd.BitWriter().bits(0, 37)),
                  self.obj(7, 3, 0, nerd.BitWriter()), nerd.BitWriter().bits(34, 7))
        if self.lobby == 1:
            self.send(self.obj(7, roadtrip.ROUTER, 1, nerd.BitWriter().bits(0, 3).bits(0, 4), type=roadtrip.PLAYER_TYPE))
        self.joined = True
        self.note('joined')

    def leave(self):
        self.raw([nerd.BitWriter().bits(2, 7).bits(5, 3).bits(0, 32).bits(1, 32)], seq=False)
        self.alive = False
        self.note('left')

    def set_state(self, state):
        if self.my_state != state:
            self.my_state = state
            self.send(self.obj(8, roadtrip.ROUTER, 1, nerd.BitWriter().bits(0, 3).bits(state, 4)))

    def console_var(self, var, value):
        self.send(self.obj(8, 3, 0, nerd.bool_var(var, value)))

    def tick(self):
        if not self.alive:
            return
        now = time.monotonic()
        self.receive()
        self.resend()
        if now - self.last_ping > 0.4:
            self.last_ping = now
            self.raw([nerd.BitWriter().bits(3, 7).bits(int(now * 1000) & 0xFFFFFFFF, 32)], seq=False)
            if self.joined:
                self.raw([nerd.BitWriter().bits(15, 7).bits(0, 2).bits(0, 7).bits(0, nerd.CAR_BODY_BITS)], seq=False)
        if not self.joined or self.lobby != 1:
            return
        st = self.rt.get('State')
        if st == roadtrip.VOTE and not self.voted and self.es is not None:
            self.voted = True
            self.send(nerd.BitWriter().bits(roadtrip.MSG_VOTE, 7).bits(0, 1).bits(0, 1).bits(1, 2).bits(self.vote_index, 32))
            self.set_state(roadtrip.VOTE)
        if st == roadtrip.CAR_SELECT and not self.picked:
            self.picked = True
            self.set_state(roadtrip.CAR_SELECT)
            self.send(self.obj(8, 1, 0, nerd.BitWriter().bits(0, 1200)))
        if self.configures and not getattr(self, '_configured', 0) == len(self.configures):
            # the game asks for the lobby's GameOptions, writes the event into them (with its default 3 laps,
            # whatever the event), then says it is done
            if not self.granted:
                if now - getattr(self, '_asked', 0) > 0.5:
                    self._asked = now
                    self.send(nerd.BitWriter().bits(10, 7).bits(6, 4).bits(0, 2).bits(1, 1).bits(0, 1).bits(0, 2))
            else:
                self._configured = len(self.configures)
                race = self.configures[-1]
                size, val = gameopts.encode({30: (8, 255), gameopts.END_CONDITION_ID: (3, 1),
                                             gameopts.NUM_LAPS_ID: (32, 3)})
                self.gopts_seq = (self.gopts_seq + 1) % 255
                w = nerd.BitWriter().bits(8, 7).bits(6, 4).bits(1, 1).bits(0, 1).bits(0, 2)
                w.bits(self.gopts_seq, 8).bits(size, 14)
                self.send(nerd.concat(w, nerd.BitWriter().bits(val, size)))
                self.gopts.update(gameopts.fields(size, val))          # its own copy says what it wrote
                self.send(nerd.write_fields(roadtrip.MSG_CONFIGURED, [('u', 32, race), ('u', 16, 1)]))
        if st == roadtrip.DRIVE and self.my_state not in (roadtrip.DRIVE, roadtrip.ARRIVED, roadtrip.PREPARE):
            self.set_state(roadtrip.DRIVE)
            self.drive_at = now
            self.ready_sent = self.loaded_sent = self.rendered = False
            self.race_start = self.finished_at = None
        if self.my_state == roadtrip.DRIVE and now - self.drive_at > self.drive_s:
            self.set_state(roadtrip.ARRIVED)
        if st == roadtrip.PREPARE and self.my_state in (roadtrip.DRIVE, roadtrip.ARRIVED):
            self.set_state(roadtrip.PREPARE)
        if st in (roadtrip.PREPARE, roadtrip.DRIVE) and self.my_state in (roadtrip.ARRIVED, roadtrip.PREPARE) and not self.ready_sent:
            self.ready_sent = True
            self.send(nerd.BitWriter().bits(nerd.MSG_READY_REQUEST, 7).bits(0, 1).bits(0, 1).bits(1, 2).bits(1, 1))
        if self.console_vars.get(nerd.CONSOLE_PARTICIPATING_IN_RACE) and not self.loaded_sent \
                and st in (roadtrip.DRIVE, roadtrip.PREPARE, roadtrip.IN_EVENT):
            self.loaded_sent = True
            self.set_state(roadtrip.IN_EVENT)
            self.console_var(nerd.CONSOLE_HAS_LOADED_CARS, True)
        if self.grids and self.loaded_sent and not self.rendered:
            self.rendered = True
            self.console_var(nerd.CONSOLE_RENDER_READY, True)
        if self.race_start and self.finish and not self.finished_at and now - self.race_start > self.race_s:
            self.finished_at = now
            blob = b'\0' * 8
            fields = [('h', 7, dict(a=0, b=0, id=0))] + [('blob', None, blob)] * 5 + [('u', 32, 0), ('u', 24, 0), ('u', 3, 0)]
            self.send(nerd.write_fields(nerd.MSG_SCORE_KEYFRAME, fields))
            self.note('finished')
        if st == roadtrip.FINALISE and self.my_state == roadtrip.IN_EVENT:
            self.set_state(roadtrip.FINALISE)
            self.events_finished += 1
            self.grids, self.race_start = 0, None
            self.console_var(nerd.CONSOLE_RENDER_READY, False)
            self.loaded_sent = self.rendered = False
            self.console_vars.pop(nerd.CONSOLE_PARTICIPATING_IN_RACE, None)
        if st == roadtrip.VOTE and self.my_state not in (None, roadtrip.VOTE) and self.voted:
            self.voted = self.picked = False                 # a new round


class Run:
    def __init__(self, gamedb, name):
        self.name, self.port = name, next(PORTS)
        self.out = tempfile.mkdtemp()
        self.relay = relay.start(self.out, threading.Lock(), self.port, gamedb=gamedb)
        self.trip = self.relay.hub.worlds['roadtrip']
        self.consoles = []
        self.fails = []

    def console(self, *a, **k):
        c = Console(self.port, *a, **k)
        self.consoles.append(c)
        return c

    def run(self, seconds, until=None):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            for c in self.consoles:
                c.tick()
            if until and until():
                return True
            time.sleep(0.01)
        return False

    def check(self, ok, what):
        if not ok:
            self.fails.append(what)
        print(f'  {"ok  " if ok else "FAIL"} {what}', flush=True)

    def errors(self):
        for c in self.consoles:
            for e in c.errors:
                self.fails.append(f'{c.name}: {e}')
                print(f'  FAIL {c.name}: {e}', flush=True)

    def rt(self):
        return self.trip.rt


def events_done(run, n):
    return run.trip.event_no >= n and run.trip.rt.state in (roadtrip.DRIVE, roadtrip.VOTE, roadtrip.CAR_SELECT) \
        and not run.trip.event_state


# ---- scenarios -------------------------------------------------------------------------------------------------

def sc_full(gamedb):
    """Two players: the whole loop - four events of one destination, then a new vote."""
    r = Run(gamedb, 'full')
    a = r.console('Host', 2533274790395904, vote=1)
    b = r.console('Guest', 2533274790395905, vote=1, race_s=2.0)
    a.join(); r.run(0.3); b.join()
    r.check(r.run(15, lambda: r.rt().state == roadtrip.CAR_SELECT), 'the vote closes, car select begins')
    first = r.rt().cand
    loc = first['locs'][1]
    r.check(r.rt().winner == 1, f'the destination voted for wins (location {loc})')
    races = []
    for n in range(1, 5):
        r.check(r.run(40, lambda: r.trip.event_no >= n and r.trip.event_state in ('racing', 'finalise', None)
                      and (r.trip.event_state != None or r.rt().state != roadtrip.PREPARE)), f'event {n} starts')
        races.append(r.rt().race())
        laps, mode = roadtrip.event_info(gamedb, races[-1])
        if mode in roadtrip.TAG_MODES:
            laps = 3                             # a tag mode's options are passed on as the game wrote them
        r.check(r.run(3, lambda: b.gopts.get(gameopts.NUM_LAPS_ID, (0, None))[1] == laps
                      and a.gopts.get(gameopts.NUM_LAPS_ID, (0, None))[1] == laps),
                f'event {n}: both consoles have its {laps} lap(s) (guest {b.gopts.get(gameopts.NUM_LAPS_ID)}, '
                f'host {a.gopts.get(gameopts.NUM_LAPS_ID)})')
        r.check(r.run(40, lambda: r.rt().state == roadtrip.FINALISE or (r.trip.event_no > n)), f'event {n}: race over')
    r.check(r.run(40, lambda: r.rt().state == roadtrip.VOTE and r.rt().cand is not first), 'after the fourth event: a new vote')
    r.check(races == first['events'][1], f'the four events of the destination in order {races}')
    r.check(a.events_finished == 4 and b.events_finished == 4, f'both consoles went through 4 finalised events ({a.events_finished}, {b.events_finished})')
    r.check(len(a.starts) == 4 and len(b.starts) == 4, 'each event had a start for both')
    r.check(r.run(3, lambda: all(c.rt.get('State') == roadtrip.VOTE and c.rt.get('CompletedEventCount') == 0
                                 and c.selections[-1][0] == tuple(r.rt().cand['locs']) for c in (a, b))),
            'the consoles see the new vote and its new destinations')
    echoes = a.echoes + b.echoes
    r.check(echoes <= 4 * 4, f'the lap counts settle: {echoes} values sent back for 4 events (no back and forth)')
    r.errors()
    return r


def sc_classes(gamedb):
    """Classes: drawn once from both garages (the guest is in free roam first, as on 2026-12-04); both see the same."""
    r = Run(gamedb, 'classes')
    g = r.console('Guest', 2533274790395905, lobby=2, garage=[1, 1, 1, 0, 2, 1, 0, 0])
    g.join(); r.run(0.5)
    a = r.console('Host', 2533274790395904, garage=[1, 1, 1, 0, 6, 10, 5, 0])
    a.join()
    r.run(2.0, lambda: a.es is not None)
    g.leave(); r.run(0.5)
    g.lobby = 1; g.join()
    r.run(3.0, lambda: g.es is not None)
    r.check(a.es is not None and g.es is not None, 'both got the vote screen')
    if a.es and g.es:
        r.check(a.es['classes'] == g.es['classes'], f'the same classes for both: {a.es["classes"]} / {g.es["classes"]}')
        r.check(all(c in (0, 1, 2, 4, 5) for c in a.es['classes']), f'only classes both have cars in ({a.es["classes"]})')
    r.errors()
    return r


def sc_rejoin(gamedb):
    """The guest leaves during the drive and comes back during the event; then the next event with both."""
    r = Run(gamedb, 'rejoin')
    a = r.console('Host', 2533274790395904)
    b = r.console('Guest', 2533274790395905)
    a.join(); b.join()
    r.check(r.run(20, lambda: r.rt().state == roadtrip.DRIVE), 'drive to the first event')
    b.leave()
    r.check(r.run(15, lambda: r.trip.event_state in ('loading', 'grid', 'starting', 'racing')), 'the host goes on alone: event 1 starts')
    r.check([p.index for p in r.trip.participants if not p.is_bot] == [1], 'only the host takes part')
    b.join()
    r.check(r.run(5, lambda: b.rt.get('State', 0) != roadtrip.INITIALISING),
            f'the guest gets the trip state on rejoining ({STATE[b.rt.get("State", 0)]})')
    r.check(b.rt.get('State') == roadtrip.DRIVE and b.rt.get('CurrentLocationId') == r.rt().cand['locs'][r.rt().winner],
            'coming in during the event, it drives to the destination (not InEvent: that waits for good)')
    r.check(r.run(30, lambda: r.trip.event_no >= 2 and r.trip.event_state == 'racing'), 'event 2 starts')
    r.check(sorted(p.index for p in r.trip.participants) == [1, 2], 'both take part in event 2')
    r.check(r.run(30, lambda: r.rt().state == roadtrip.FINALISE), 'event 2 ends')
    r.errors()
    return r


def sc_roles(gamedb):
    """The guest's console starts the trip (it configures the events); the host joins later."""
    r = Run(gamedb, 'roles')
    b = r.console('Guest', 2533274790395905, vote=2)
    a = r.console('Host', 2533274790395904, vote=0)
    b.join()
    r.run(1.0)
    a.join()
    r.check(r.run(20, lambda: r.rt().state == roadtrip.CAR_SELECT), 'car select')
    r.check(r.run(2, lambda: b.configures) and not a.configures,
            'the console in the session longest configures the event')
    r.check(r.run(40, lambda: r.trip.event_no >= 1 and r.trip.event_state == 'racing'), 'event 1 starts')
    r.check(r.run(30, lambda: r.rt().state == roadtrip.FINALISE), 'event 1 ends')
    r.errors()
    return r


def sc_loss(gamedb):
    """A bad line: 10 % of the packets lost each way for the guest; two events."""
    r = Run(gamedb, 'loss')
    a = r.console('Host', 2533274790395904)
    b = r.console('Guest', 2533274790395905, loss=0.10)
    a.join(); b.join()
    r.check(r.run(40, lambda: r.trip.event_no >= 1 and r.trip.event_state == 'racing'), 'event 1 starts')
    r.check(sorted(p.index for p in r.trip.participants) == [1, 2], 'both take part')
    r.check(r.run(40, lambda: r.trip.event_no >= 2 or r.rt().state == roadtrip.FINALISE), 'event 1 ends')
    r.check(r.run(40, lambda: r.trip.event_no >= 2 and r.trip.event_state == 'racing'), 'event 2 starts')
    r.errors()
    return r


def sc_parallel(gamedb):
    """Free roam next to the trip: its player sees nothing of the trip, the trip runs on."""
    r = Run(gamedb, 'parallel')
    f = r.console('Roamer', 2533274790395906, lobby=2)
    a = r.console('Host', 2533274790395904)
    b = r.console('Guest', 2533274790395905)
    f.join(); a.join(); b.join()
    r.check(r.run(40, lambda: r.trip.event_no >= 1 and r.trip.event_state == 'racing'), 'event 1 starts')
    r.check(not f.rt and not f.configures and not f.starts, 'the free roam player got nothing of the trip')
    free = r.relay
    r.check(len(free.peers) == 1 and len(r.trip.peers) == 2, 'one player in free roam, two on the trip')
    r.check(free.leader == 1, 'the free roam session has its leader')
    r.errors()
    return r


def sc_switch(gamedb):
    """A player goes from free roam to the trip and back (a new OpenConnection from the same address)."""
    r = Run(gamedb, 'switch')
    a = r.console('Host', 2533274790395904, lobby=2)
    a.join(); r.run(0.5)
    r.check(len(r.relay.peers) == 1, 'in free roam')
    a.lobby = 1; a.join(); r.run(1.0)
    r.check(len(r.relay.peers) == 0 and len(r.trip.peers) == 1, 'moved to the trip, gone from free roam')
    r.check(r.run(5, lambda: a.rt.get('State') == roadtrip.VOTE), 'the vote is shown')
    a.lobby = 2; a.join(); r.run(1.0)
    r.check(len(r.relay.peers) == 1 and len(r.trip.peers) == 0, 'back in free roam, gone from the trip')
    r.run(1.0)
    r.check(r.rt().state == roadtrip.INITIALISING, 'the empty trip starts over')
    r.errors()
    return r


def sc_late_vote(gamedb):
    """The host votes at once; the guest's game needs a few seconds more to get into the session (as at 21:21 on
    2026-12-04). The vote must not close before the guest could vote."""
    r = Run(gamedb, 'late_vote')
    a = r.console('Host', 2533274790395904, vote=0)
    b = r.console('Guest', 2533274790395905, vote=2, garage=[1, 1, 1, 0, 2, 1, 0, 0])
    a.join()
    b.s.sendto(b'FH2C!{"2533274790395905": [1, 1, 1, 0, 2, 1, 0, 0]}', ('127.0.0.1', r.port))   # it is joining
    r.run(roadtrip.ALL_VOTED_MS / 1000 + 1.5)
    r.check(r.rt().state == roadtrip.VOTE, 'the vote is still open while the guest is on its way')
    b.join()
    r.check(r.run(10, lambda: r.rt().state == roadtrip.CAR_SELECT), 'the vote closes')
    r.check(r.rt().counts() == [1, 0, 1], f'both votes counted ({r.rt().counts()})')
    r.errors()
    return r


def sc_all_leave(gamedb):
    """Everyone leaves in the middle of an event: the trip starts over for the next players."""
    r = Run(gamedb, 'all_leave')
    a = r.console('Host', 2533274790395904)
    b = r.console('Guest', 2533274790395905)
    a.join(); b.join()
    r.check(r.run(40, lambda: r.trip.event_state == 'racing'), 'event 1 starts')
    a.leave(); b.leave()
    r.run(1.0)
    r.check(not r.trip.peers and r.rt().state == roadtrip.INITIALISING, 'the trip is reset')
    r.check(not r.trip.event_state, 'no event is left running')
    c = r.console('New', 2533274790395907)
    c.join()
    r.check(r.run(5, lambda: c.rt.get('State') == roadtrip.VOTE), 'a new player gets a new vote')
    r.errors()
    return r


def sc_laps(gamedb):
    """Lap counts: the GameOptions the host writes (3 laps for everything) get the event's own count."""
    r = Run(gamedb, 'laps')
    rt = roadtrip.RoadTrip(r.trip, gamedb)
    rt.winner, rt.idx = 0, 0
    import sqlite3
    db = sqlite3.connect(gamedb)
    pick = {}
    for ev, laps, mode in db.execute('SELECT AnthemOnlineEventId, NumLaps, RaceModeId FROM AnthemOnlineEvents '
                                     'WHERE RoadTripLocationId > 0 ORDER BY AnthemOnlineEventId'):
        kind = 'tag' if mode in roadtrip.TAG_MODES else 'sprint' if laps == 1 else 'circuit3' if laps == 3 else 'circuit'
        pick.setdefault(kind, (ev, laps))
    db.close()

    def opts(end, laps):
        size, val = gameopts.encode({30: (8, 255), gameopts.END_CONDITION_ID: (3, end), gameopts.NUM_LAPS_ID: (32, laps)})
        return nerd.BitWriter().bits(val, size)

    def lap_values(w):
        f = gameopts.fields(w.pos, w.val)
        return f.get(gameopts.END_CONDITION_ID, (0, None))[1], f.get(gameopts.NUM_LAPS_ID, (0, None))[1]

    for kind, (ev, laps) in sorted(pick.items()):
        rt.cand = dict(locs=[1, 2, 3], events=[[ev] * 4] * 3, classes=[0, 0, 0])
        out = rt.fix_laps(opts(1, 3))
        if kind == 'tag':
            r.check(out is None, f'tag event {ev}: options left as they are')
        elif laps == 3:
            r.check(out is None, f'3-lap event {ev}: nothing to change')
        else:
            ok = out is not None and lap_values(out[0]) == (1, laps) and lap_values(out[1]) == (None, laps) \
                and gameopts.fields(out[0].pos, out[0].val).get(30) == (8, 255)
            r.check(ok, f'{kind} event {ev}: 3 laps become {laps}, the other options stay, the host gets the change')
    ev, laps = pick['circuit']
    rt.cand = dict(locs=[1, 2, 3], events=[[ev] * 4] * 3, classes=[0, 0, 0])
    out = rt.fix_laps(opts(0, 0))
    r.check(out is not None and lap_values(out[0]) == (1, laps) and lap_values(out[1]) == (1, laps),
            f'no end condition and 0 laps become the laps end condition and {laps}')
    # the host console sends back each value it is given, one per update (2026-12-06): no endless back and forth
    ev, laps = pick['sprint']
    rt.cand = dict(locs=[1, 2, 3], events=[[ev] * 4] * 3, classes=[0, 0, 0])

    def one(vid, width, v):
        size, val = gameopts.encode({vid: (width, v)})
        return nerd.BitWriter().bits(val, size)
    out = rt.fix_laps(one(gameopts.NUM_LAPS_ID, 32, 1))
    r.check(out is not None and lap_values(out[1]) == (1, None), 'sprint: only the lap count written: the end condition is added')
    r.check(rt.fix_laps(one(gameopts.END_CONDITION_ID, 3, 1)) is None, 'its echo (end condition alone) changes nothing')
    r.check(rt.fix_laps(one(gameopts.NUM_LAPS_ID, 32, 1)) is None, 'the lap count alone again changes nothing')
    out = rt.fix_laps(one(gameopts.NUM_LAPS_ID, 32, 3))
    r.check(out is not None and lap_values(out[1]) == (None, 1), 'the game writes 3 laps again: set back to 1')
    rt.idx = 1
    out = rt.fix_laps(one(gameopts.END_CONDITION_ID, 3, 1))
    r.check(out is not None and lap_values(out[1]) == (None, 1), 'the next event starts over: its lap count is added')
    rt.idx = 0
    # four events of a destination are on four tracks (152 and 153 share track 840 and came in a row on 2026-12-06)
    import random as _random
    db = sqlite3.connect(gamedb)
    track = dict(db.execute('SELECT AnthemOnlineEventId, TrackId FROM AnthemOnlineEvents'))
    db.close()
    twice = sum(len({track[e] for e in evs}) < len(evs)
                for seed in range(300) for evs in roadtrip.pick_candidates(gamedb, 2, rng=_random.Random(seed))['events'])
    r.check(twice == 0, f'300 votes: no destination has a track twice ({twice})')
    bad = nerd.BitWriter().bits(1023, 10).bits(0, 5)
    r.check(rt.fix_laps(bad) is None, 'options that can\'t be read are passed on as they are')
    rt.winner = -1
    r.check(rt.fix_laps(opts(1, 3)) is None, 'no destination yet: nothing is changed')
    return r


SCENARIOS = dict(full=sc_full, laps=sc_laps, classes=sc_classes, rejoin=sc_rejoin, roles=sc_roles, loss=sc_loss,
                 parallel=sc_parallel, switch=sc_switch, late_vote=sc_late_vote, all_leave=sc_all_leave)


def run_one(gamedb, name, log_path):
    """One scenario in this process: our check lines to the terminal, the server's log to log_path."""
    real = sys.stdout
    log = open(log_path, 'w')
    sys.stdout = Tee(real, log)
    try:
        run = SCENARIOS[name](gamedb)
        fails = run.fails
    except Exception:
        import traceback
        traceback.print_exc(file=real)
        fails = ['crashed']
    sys.stdout.flush()
    return 1 if fails else 0


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    if not args:
        print(__doc__)
        return 2
    gamedb, names = args[0], args[1:] or list(SCENARIOS)
    if '--one' in sys.argv:
        code = run_one(gamedb, names[0], os.path.join(tempfile.gettempdir(), f'sim_roadtrip_{names[0]}.log'))
        os._exit(code)                       # the server's threads don't stop on their own
    import subprocess
    failed = []
    for name in names:
        # each scenario in a process of its own: its own server, its own log, nothing left running from the last
        print(f'== {name}: {SCENARIOS[name].__doc__.splitlines()[0]}', flush=True)
        if subprocess.call([sys.executable, os.path.abspath(__file__), gamedb, name, '--one']):
            failed.append(name)
    print()
    print('ALL PASSED' if not failed else 'FAILED: ' + ', '.join(failed))
    print(f'server logs: {os.path.join(tempfile.gettempdir(), "sim_roadtrip_<scenario>.log")}')
    return 1 if failed else 0


class Tee:
    """Our check lines to the terminal; the server's own lines only to the log file."""
    def __init__(self, real, log):
        self.real, self.log = real, log

    def write(self, s):
        self.log.write(s)
        if s.startswith('  ok') or s.startswith('  FAIL'):
            self.real.write(s + ('' if s.endswith('\n') else '\n'))

    def flush(self):
        self.log.flush()
        self.real.flush()


if __name__ == '__main__':
    sys.exit(main())
