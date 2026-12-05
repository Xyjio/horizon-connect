"""Starts fh2srv.py and copies everything it prints (relay events included) into logs\\server-<date>.log,
so a problem can be looked at after the window is closed. Arguments are passed to fh2srv.py unchanged."""
import datetime, glob, os, runpy, sys, time

here = os.path.dirname(os.path.abspath(__file__))
os.makedirs(os.path.join(here, 'logs'), exist_ok=True)


MONTH = 30 * 86400
LOGS_MAX_BYTES = 200 * 1024 * 1024


def tidy():
    """Old records don't pile up (run at every server start):
    - server logs: older than a month go, and at most the newest 30 stay, together at most 200 MB;
    - capture lists over 20 MB are moved to *.old.jsonl (the one before goes); an old one older than a month goes;
    - request bodies (captures/*.bin) older than 7 days go."""
    now = time.time()
    try:
        logs = sorted(glob.glob(os.path.join(here, 'logs', 'server-*.log')), key=os.path.getmtime, reverse=True)
        total = 0
        for i, f in enumerate(logs):
            total += os.path.getsize(f)
            if i >= 30 or now - os.path.getmtime(f) > MONTH or total > LOGS_MAX_BYTES:
                os.remove(f)
        caps = os.path.join(here, 'captures')
        for name in ('requests.jsonl', 'udp.jsonl'):
            f = os.path.join(caps, name)
            if os.path.isfile(f) and os.path.getsize(f) > 20 * 1024 * 1024:
                os.replace(f, f[:-len('.jsonl')] + '.old.jsonl')
            old = f[:-len('.jsonl')] + '.old.jsonl'
            if os.path.isfile(old) and now - os.path.getmtime(old) > MONTH:
                os.remove(old)
        for f in glob.glob(os.path.join(caps, '*.bin')):
            if now - os.path.getmtime(f) > 7 * 86400:
                os.remove(f)
    except OSError:
        pass

tidy()
log = open(os.path.join(here, 'logs', datetime.datetime.now().strftime('server-%Y-%m-%d_%H-%M-%S.log')),
           'a', encoding='utf-8', buffering=1)


class Tee:
    def __init__(self, stream):
        self.stream = stream

    def write(self, s):
        try:
            self.stream.write(s)
        except UnicodeEncodeError:
            self.stream.write(s.encode(self.stream.encoding or 'ascii', 'replace').decode(self.stream.encoding or 'ascii'))
        log.write(s)
        return len(s)

    def flush(self):
        self.stream.flush()
        log.flush()


sys.stdout, sys.stderr = Tee(sys.stdout), Tee(sys.stderr)
sys.argv = [os.path.join(here, 'fh2srv.py')] + sys.argv[1:]
runpy.run_path(sys.argv[0], run_name='__main__')
