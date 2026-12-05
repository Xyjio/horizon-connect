// Crash reports. A run that didn't end normally (no "exit:" line at the end of its log: a crash, or the game
// killed) is noticed at the next start; a popup asks the player whether to send a report. With "Yes" the previous
// run's log (and, on the host, the end of the server log of that time) goes to the project's report service
// (tools/report-worker: a Cloudflare Worker that passes it on to the developer's Discord channel). IP addresses in
// the logs are made unrecognisable before sending. [report] Ask=0 turns the question off.

#include <ctype.h>

#define REPORT_HOST L"horizon-connect-reports.horizon-connect.workers.dev"
#define REPORT_PATH L"/report"
#define REPORT_MARK "crash report: on"               // written at start: a log without it is from an older version
#define REPORT_EXIT "exit: the game closed normally"  // written when the process ends normally (DllMain)
#define REPORT_MAX_LOG (3u * 1024 * 1024)
#define REPORT_MAX_SERVER (1u * 1024 * 1024)

static wchar_t g_reportDir[MAX_PATH];     // the plugin folder (ends with a backslash)
static char g_reportReason[600];
static FILETIME g_reportSince;            // when the previous run started (its log's creation time)

// Reads at most the last `max` bytes of a file. *len gets the size; the caller frees.
static char *report_tail(const wchar_t *path, size_t max, size_t *len, FILETIME *created, FILETIME *written) {
  HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
  if (f == INVALID_HANDLE_VALUE) return NULL;
  LARGE_INTEGER size; char *buf = NULL; *len = 0;
  if (created || written) GetFileTime(f, created, NULL, written);
  if (GetFileSizeEx(f, &size) && size.QuadPart > 0) {
    size_t want = (size_t)size.QuadPart > max ? max : (size_t)size.QuadPart;
    LARGE_INTEGER at; at.QuadPart = size.QuadPart - (LONGLONG)want;
    buf = malloc(want + 1);
    DWORD got = 0;
    if (buf && SetFilePointerEx(f, at, NULL, FILE_BEGIN) && ReadFile(f, buf, (DWORD)want, &got, NULL)) { buf[got] = 0; *len = got; }
    else { free(buf); buf = NULL; }
  }
  CloseHandle(f);
  return buf;
}

// IPv4 addresses keep their first two numbers (a.b.x.x), IPv6 ones their first group ([2a02:x]): who is who
// stays readable by the peer numbers in the log, where they are doesn't.
static void report_mask(char *s, size_t len) {
  for (size_t i = 0; i < len; i++) {
    if (isdigit((unsigned char)s[i]) && (i == 0 || (!isalnum((unsigned char)s[i - 1]) && s[i - 1] != '.'))) {
      size_t p = i; int parts = 0, ok = 1; size_t dots[3];
      for (;;) {
        size_t start = p;
        while (p < len && isdigit((unsigned char)s[p]) && p - start < 3) p++;
        if (p == start) { ok = 0; break; }
        if (++parts == 4) break;
        if (p >= len || s[p] != '.') { ok = 0; break; }
        dots[parts - 1] = p++;
      }
      if (ok && parts == 4 && (p >= len || (!isalnum((unsigned char)s[p]) && !(s[p] == '.' && p + 1 < len && isdigit((unsigned char)s[p + 1]))))) {
        for (size_t k = dots[1] + 1; k < p; k++) if (k != dots[2]) s[k] = isdigit((unsigned char)s[k]) ? 'x' : s[k];
        i = p;
      }
    } else if (s[i] == '[') {   // [2a02:8070:...]:port
      size_t p = i + 1, colons = 0, first = 0;
      while (p < len && p - i < 48 && (isxdigit((unsigned char)s[p]) || s[p] == ':' || s[p] == '.')) { if (s[p] == ':' && !colons++) first = p; p++; }
      if (p < len && s[p] == ']' && colons >= 2 && first > i + 1) {   // a global one; [::ffff:a.b.c.d] is left to the IPv4 rule
        for (size_t k = first + 1; k < p; k++) if (s[k] != ':') s[k] = 'x';
        i = p;
      }
    }
  }
}

// Was the previous run's log (HorizonConnect.prev.log) cut off? Sets the reason line.
static int report_check(void) {
  wchar_t prev[MAX_PATH]; _snwprintf(prev, MAX_PATH, L"%lsHorizonConnect.prev.log", g_reportDir);
  size_t len = 0; FILETIME written;
  char *log = report_tail(prev, REPORT_MAX_LOG, &len, &g_reportSince, &written);
  if (!log) return 0;
  int crashed = 0;
  // Only logs of versions that write the exit line count, and only when it isn't there.
  if (strstr(log, REPORT_MARK) && !strstr(log, REPORT_EXIT)) {
    crashed = 1;
    char *last = NULL, *p = log;
    while ((p = strstr(p, "EXCEPTION ")) != NULL) { last = p; p++; }
    if (last) {
      size_t n = strcspn(last, "\r\n");
      snprintf(g_reportReason, sizeof g_reportReason, "%.*s", (int)(n < 500 ? n : 500), last);
    } else snprintf(g_reportReason, sizeof g_reportReason, "ended without closing (no exception in the log: killed, hang, or a crash the log didn't see)");
  }
  free(log);
  return crashed;
}

static void mp_add(char **buf, size_t *len, size_t *cap, const void *data, size_t n) {
  if (!*buf) return;
  if (*len + n + 1 > *cap) {
    size_t c = (*cap + n) * 2; char *g = realloc(*buf, c);
    if (!g) { free(*buf); *buf = NULL; return; }
    *buf = g; *cap = c;
  }
  memcpy(*buf + *len, data, n); *len += n;
}
static void mp_field(char **buf, size_t *len, size_t *cap, const char *name, const char *value) {
  char head[200]; int n = snprintf(head, sizeof head, "--hcreport\r\nContent-Disposition: form-data; name=\"%s\"\r\n\r\n", name);
  mp_add(buf, len, cap, head, (size_t)n); mp_add(buf, len, cap, value, strlen(value)); mp_add(buf, len, cap, "\r\n", 2);
}
static void mp_file(char **buf, size_t *len, size_t *cap, const char *filename, const char *data, size_t n) {
  char head[300]; int h = snprintf(head, sizeof head,
    "--hcreport\r\nContent-Disposition: form-data; name=\"file\"; filename=\"%s\"\r\nContent-Type: text/plain; charset=utf-8\r\n\r\n", filename);
  mp_add(buf, len, cap, head, (size_t)h); mp_add(buf, len, cap, data, n); mp_add(buf, len, cap, "\r\n", 2);
}

// The newest server log written while the previous run was going (the host's), or NULL.
static char *report_server_log(size_t *len) {
  wchar_t pattern[MAX_PATH], best[MAX_PATH] = L""; FILETIME bestTime = { 0 };
  _snwprintf(pattern, MAX_PATH, L"%lsHorizonConnect\\server\\logs\\server-*.log", g_reportDir);
  WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(pattern, &fd);
  if (h == INVALID_HANDLE_VALUE) return NULL;
  do {
    if (CompareFileTime(&fd.ftLastWriteTime, &g_reportSince) >= 0 && CompareFileTime(&fd.ftLastWriteTime, &bestTime) > 0) {
      bestTime = fd.ftLastWriteTime; _snwprintf(best, MAX_PATH, L"%lsHorizonConnect\\server\\logs\\%ls", g_reportDir, fd.cFileName);
    }
  } while (FindNextFileW(h, &fd));
  FindClose(h);
  return best[0] ? report_tail(best, REPORT_MAX_SERVER, len, NULL, NULL) : NULL;
}

// Sends the report; returns the HTTP status (0: no connection).
static DWORD report_send(void) {
  size_t cap = 64 * 1024, len = 0; char *body = malloc(cap);
  char version[32], gamertag[96], system[200];
  snprintf(version, sizeof version, "%s", HC_VERSION);
  WideCharToMultiByte(CP_UTF8, 0, g_gamertag, -1, gamertag, sizeof gamertag, NULL, NULL);
  OSVERSIONINFOW ov = { sizeof ov };
  typedef LONG (WINAPI *RtlGetVersionFn)(OSVERSIONINFOW *);
  RtlGetVersionFn rgv = (RtlGetVersionFn)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
  if (rgv) rgv(&ov);
  snprintf(system, sizeof system, "Windows %lu.%lu.%lu, %s", ov.dwMajorVersion, ov.dwMinorVersion, ov.dwBuildNumber,
           g_pluginMode ? "Azimuth 1.0.x (Extra Options)" : "Azimuth 0.9.x");
  mp_field(&body, &len, &cap, "version", version);
  mp_field(&body, &len, &cap, "reason", g_reportReason);
  mp_field(&body, &len, &cap, "gamertag", gamertag);
  mp_field(&body, &len, &cap, "system", system);
  wchar_t prev[MAX_PATH]; _snwprintf(prev, MAX_PATH, L"%lsHorizonConnect.prev.log", g_reportDir);
  size_t n = 0; char *log = report_tail(prev, REPORT_MAX_LOG, &n, NULL, NULL);
  if (log) { report_mask(log, n); mp_file(&body, &len, &cap, "HorizonConnect-crashed-run.log", log, n); free(log); }
  char *srv = report_server_log(&n);
  if (srv) { report_mask(srv, n); mp_file(&body, &len, &cap, "server-end.log", srv, n); free(srv); }
  mp_add(&body, &len, &cap, "--hcreport--\r\n", 14);
  if (!body) return 0;

  DWORD status = 0;
  HINTERNET s = WinHttpOpen(L"HorizonConnect/" HC_VERSION_W, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  HINTERNET c = s ? WinHttpConnect(s, REPORT_HOST, INTERNET_DEFAULT_HTTPS_PORT, 0) : NULL;
  HINTERNET r = c ? WinHttpOpenRequest(c, L"POST", REPORT_PATH, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : NULL;
  if (r) {
    WinHttpSetTimeouts(r, 10000, 10000, 30000, 30000);
    const wchar_t *headers = L"Content-Type: multipart/form-data; boundary=hcreport\r\n";
    if (WinHttpSendRequest(r, headers, (DWORD)-1, body, (DWORD)len, (DWORD)len, 0) && WinHttpReceiveResponse(r, NULL)) {
      DWORD sz = sizeof status;
      WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
    }
    WinHttpCloseHandle(r);
  }
  if (c) WinHttpCloseHandle(c);
  if (s) WinHttpCloseHandle(s);
  free(body);
  logf("crash report: sent %zu bytes, status %lu", len, status);
  return status;
}

static int report_german(void) { return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_GERMAN; }

static DWORD WINAPI report_thread(void *unused) {
  (void)unused;
  int de = report_german();
  int answer = MessageBoxW(NULL,
    de ? L"Forza Horizon 2 wurde beim letzten Mal nicht normal beendet, vermutlich ein Absturz.\n\n"
         L"Soll Horizon Connect einen Fehlerbericht an den Entwickler schicken? Er hilft, den Fehler zu finden und zu beheben.\n\n"
         L"Gesendet werden: das Horizon-Connect-Log des letzten Starts, beim Host das Ende des Server-Logs, die Version, die Windows-Version und dein Name in Horizon Connect. "
         L"IP-Adressen werden vorher unkenntlich gemacht. Sonst nichts.\n\nBericht senden?"
       : L"Forza Horizon 2 didn't close normally last time, most likely a crash.\n\n"
         L"Should Horizon Connect send an error report to the developer? It helps to find and fix the problem.\n\n"
         L"What is sent: the Horizon Connect log of the last run, on the host the end of the server log, the version, the Windows version and your name in Horizon Connect. "
         L"IP addresses are made unrecognisable first. Nothing else.\n\nSend the report?",
    L"Horizon Connect", MB_YESNO | MB_ICONWARNING | MB_TOPMOST | MB_SETFOREGROUND);
  if (answer != IDYES) { logf("crash report: the player chose not to send it"); return 0; }
  DWORD status = report_send();
  if (status == 200)
    MessageBoxW(NULL, de ? L"Danke! Der Bericht ist angekommen." : L"Thank you! The report was received.", L"Horizon Connect",
                MB_OK | MB_ICONINFORMATION | MB_TOPMOST | MB_SETFOREGROUND);
  else {
    wchar_t text[600];
    _snwprintf(text, 600, de ? L"Der Bericht konnte nicht gesendet werden (%lu). Das Log liegt hier:\n%lsHorizonConnect.prev.log"
                             : L"The report couldn't be sent (%lu). The log is here:\n%lsHorizonConnect.prev.log", status, g_reportDir);
    MessageBoxW(NULL, text, L"Horizon Connect", MB_OK | MB_ICONINFORMATION | MB_TOPMOST | MB_SETFOREGROUND);
  }
  return 0;
}

// At start, after the log was moved to HorizonConnect.prev.log and the new one opened.
static void report_start(const wchar_t *dir) {
  wcsncpy(g_reportDir, dir, MAX_PATH - 1);
  int crashed = report_check();
  // (the reason isn't repeated here: this log's own check must not find the old exception again)
  logf(REPORT_MARK " (the last run %s)", crashed ? "ended without closing: asking to send a report" : "closed normally, or had no crash report yet");
  if (!crashed || !GetPrivateProfileIntW(L"report", L"Ask", 1, g_ini)) return;
  HANDLE t = CreateThread(NULL, 0, report_thread, NULL, 0, NULL);
  if (t) CloseHandle(t);
}

// DllMain on the process's normal end: one line, written without the log's lock (other threads are gone).
static void report_exit(void) {
  if (g_log == INVALID_HANDLE_VALUE) return;
  static const char line[] = REPORT_EXIT "\r\n";
  DWORD w; WriteFile(g_log, line, sizeof line - 1, &w, NULL);
}
