// Horizon Connect's pages in the game's own menus. Included by horizonconnect.c after online.c.
//
// The native-UI technique (a standalone VideoOptions page with its own XAML URI served from the plugin's media
// directory, properties registered on the VideoOptions type, hiding the pause page behind it, text lists made in
// the game's own collection type) is adapted from "EO Weather Control" (Set Time & Weather FH2 by Pantsedit,
// Extra Options integration) and Extra Options' native Video settings rows by Arthur (RokkuDayo,
// github.com/RokkuDayo/ForzaHorizon2_ExtraOptions); GPL-3.0. This file, and HorizonConnect.dll built with it, are
// therefore GPL-3.0 as well; see LICENSE-GPL3.txt. Game addresses are for Forza Horizon 2 1.0.0.64.
//
// Two ways in (texts German or English, following the game's language: TR()):
//
//   The game's own online tiles (pause menu, Social: Freie Fahrt Online, Online-Autotour, and the private ones)
//   open the server list for that kind of session: an address on the clipboard ("New: ..."), My server, the saved
//   servers - each with who is on it - and "Enter an address". A joins.
//
//   F12 (or View; [menu] Key= picks another key) in the free roam's pause menu opens HORIZON CONNECT to manage it:
//   an address on the clipboard (A saves it), My server (its page: start/stop, join, address for friends, name), the
//   saved servers (a page each: join free roam / Road Trip, copy the address, rename, delete) and "Add server".
//
// The first time the server list opens after updating to 1.4, a guide to click through comes first: one big tile
// per step (A next, B back; B on the first step and A on the last go on to the list). Once.
//
// Every action is a row (A); B goes back. There are no hidden buttons.
//
// Input: the page's own button handler (VideoOptions vtable +0x578) is hooked so A and X are ours (the game's A
// would accept and close the page); Y arrives through the page's "reset to defaults" slot. The game's list
// doesn't report which row has the focus, so up/down are counted along (g_cursor).
//
// One of our pages is open at a time; moving between them closes the current one and opens the next as soon as
// the pause menu is free again (so nothing goes stale and nothing stacks). Joining closes the page and starts
// the game's own "Private Free Roam Online" (the pause menu's online_private_freeroam transition), or its private
// Road Trip (online_private_roadtrip): the host's server runs both sessions side by side (relay.py's Hub).

#include <stdint.h>
#include <stdarg.h>

typedef void (*UiAction)(void *);
static unsigned char *const g_game = (unsigned char *)0x140000000ULL;

enum {
  UI_DELETE = 0x257730, UI_LANGUAGE = 0x3662990, UI_PADS = 0x365d7c8, UI_PADS_VTABLE = 0x2e7a2e8,
  UI_MODE_MANAGER = 0x34c0f40, UI_MODE_GET = 0x2129a0, UI_GET_VALUE = 0x15e0f10, UI_MAKE_STRING = 0x13fe8e0,
  UI_SET_VALUE = 0x15f8a70, UI_KEY_VISIBILITY = 0x36a47b0, UI_KEY_OPACITY = 0x36a5a08, UI_BOX_ENUM = 0x336a10,
  UI_BOX_FLOAT = 0x336ac0, UI_FIND_NAME = 0xc63120, UI_VIDEO_FACTORY = 0xb11e30, UI_VIDEO_VTABLE = 0x2e60370,
  UI_WSTRING_ASSIGN = 0x22c570, UI_SCREENS = 0x1412fe0,
  SLOT_PAUSE_INIT = 0x2e14310, SLOT_PAUSE_UPDATE = 0x2e14350, SLOT_VIDEO_RESET = 0x2e60900,
  SLOT_VIDEO_BUTTON = 0x2e608e8,          // VideoOptions vtable +0x578: (page, button, pressed) -> handled
  PROP_REGISTER = 0x155ee30, PROP_REGISTRY = 0x35470d0, PROP_TYPE_INIT = 0xeca710, PROP_OBJECT_INIT = 0x143eb80,
  PROP_INT_TEMPLATE = 0xed81f0, PROP_LIST_TEMPLATE = 0xed77d0, PROP_BOX_INT = 0x4702d0, PROP_CHANGED = 0xcf9c60,
  COLL_TYPE = 0x1476110, COLL_ALLOCATE = 0x14424e0, COLL_INIT = 0xaefd60, COLL_INSERT = 0xb52170,
  PAGE_FIRE_TRANSITION = 0x1422f10,      // (page, transition id): what the pause tiles call
  PRIVATE_FREEROAM_ID = 0x352e2a8,       // the "online_private_freeroam" transition id (+0x10 of its global)
  PRIVATE_FREEROAM_TILE = 0xde7e20,      // lea rdx, [PRIVATE_FREEROAM_ID] in that tile's handler
  PUBLIC_FREEROAM_ID = 0x352ce90,        // "online_public_freeroam" (the Social tab's Freie Fahrt Online tile)
  PUBLIC_ROADTRIP_ID = 0x352f9d0,        // "online_public_roadtrip" (its Online-Autotour tile)
  FIRE_TRANSITION_NEXT = 0x335f20,       // what PAGE_FIRE_TRANSITION passes the transition on to (behavior + 0x60, id)
  PRIVATE_ROADTRIP_ID = 0x352f1f8,       // the "online_private_roadtrip" transition id (+0x10 of its global 0x352f1e8)
  PRIVATE_ROADTRIP_TILE = 0xde79b7,      // lea rdx, [PRIVATE_ROADTRIP_ID] in that tile's handler (140DE7980)
  // That handler first calls 1409D17E0(*[0x34D5C58], 1, 1, 1) - three fields of the online-mode object
  // (+0x1D8, +0x1DC, +0x1E0); the free roam tile does the same with 2, 1, 1 after its transition.
  ONLINE_MODE_SET = 0x9d17e0, ONLINE_MODE_OBJECT = 0x34d5c58,
};

typedef struct {
  void **vtable;
  unsigned char header[0x20];
  void *getter, *setter, *unused;
  const char *name;
  void *type;
  uint64_t flags;
} UiProperty;
typedef struct UiLink { UiProperty *property; struct UiLink *next; } UiLink;
_Static_assert(sizeof(UiProperty) == 0x58, "native property layout");

static int g_menuKey = VK_F12;      // [menu] Key=: F12 by default. Not F5-F9: the Azimuth Mapper's hotkeys (F6 switches
static wchar_t g_menuKeyName[16] = L"F12";   // its mouse pointer mode, which takes W/S away from gas and brake)

// Reads [menu] Key= (F1-F24, A-Z, 0-9, Insert, Delete, Home, End, PageUp, PageDown, a code 0xNN, or None).
static void menu_key_load(void) {
  wchar_t k[16] = L"";
  GetPrivateProfileStringW(L"menu", L"Key", L"F12", k, 16, g_ini);
  static const struct { const wchar_t *n; int vk; } named[] = {
    { L"Insert", VK_INSERT }, { L"Delete", VK_DELETE }, { L"Home", VK_HOME }, { L"End", VK_END },
    { L"PageUp", VK_PRIOR }, { L"PageDown", VK_NEXT }, { L"None", 0 } };
  int vk = -1;
  if ((k[0] == L'F' || k[0] == L'f') && k[1] >= L'1' && k[1] <= L'9') { int n = _wtoi(k + 1); if (n >= 1 && n <= 24) vk = VK_F1 + n - 1; }
  else if (k[0] == L'0' && (k[1] == L'x' || k[1] == L'X')) vk = (int)wcstol(k, NULL, 16) & 0xFF;
  else if (k[0] && !k[1] && iswalnum(k[0])) vk = towupper(k[0]);
  else for (size_t i = 0; i < sizeof named / sizeof *named; i++) if (!_wcsicmp(k, named[i].n)) vk = named[i].vk;
  if (vk < 0) { logf("menu: [menu] Key=%ls isn't a key I know; using F12", k); return; }
  g_menuKey = vk; wcsncpy(g_menuKeyName, k, 15);
}
#define PAD_A 0x1000
#define PAD_X 0x4000
#define PAD_VIEW 0x20
#define PAGE_POOL 100           // page files exist before the game starts (it doesn't see files added later)
#define MAX_SERVERS 12   // what fits on the server list's page: 6 x 2 small tiles
#define MAX_ROWS 40

enum { PAGE_NONE, PAGE_LIST, PAGE_EDIT, PAGE_HOST, PAGE_JOIN, PAGE_SERVER, PAGE_KIND, PAGE_INTRO, PAGE_SERVERS };
enum { ROW_OWN, ROW_SERVER, ROW_ADD, ROW_HOST, ROW_NAME, ROW_ADDRESS, ROW_SAVE, ROW_CANCEL, ROW_DELETE,
       ROW_STATUS, ROW_HOSTADDR, ROW_HOSTTOGGLE, ROW_OWNNAME, ROW_SETUP, ROW_HOSTJOIN, ROW_EMPTY, ROW_UPDATE, ROW_AGENTGONE, ROW_NEWAGENT,
       ROW_FREEROAM, ROW_ROADTRIP, ROW_CLIP, ROW_HOSTMENU, ROW_COPYADDR, ROW_RENAME, ROW_SRVDELETE, ROW_KIND, ROW_INTRO, ROW_SERVERS };
// A guide to click through (one step per page: A next, B back), shown once in front of the server list after an
// update that changed the menu ([menu] IntroSeen=).
#define INTRO_VERSION L"1.4"
static wchar_t g_introNote[MAX_ROWS][400];   // the guide page's text (its tile's status line)
static wchar_t g_introCount[96];             // its orange line: step n of m
static int g_introStep;                      // the guide's page: 0 .. INTRO_STEPS - 1
static int intro_due(void) {
  wchar_t seen[16] = L"";
  GetPrivateProfileStringW(L"menu", L"IntroSeen", L"", seen, 16, g_ini);
  return wcscmp(seen, INTRO_VERSION) != 0;
}
static int g_pageTiles;   // the open page is tiles (left/right) rather than rows (up/down)
static int g_pageGrid;    // the open page is a grid of GRID_COLS columns (left/right and up/down)
#define COUNT_ROW(i) ((i) + MAX_ROWS / 2)   // a tile's second line (its player count) uses the upper half of the rows' values
static int g_fromKind;   // the server tiles were opened from F12's first page (B goes back to it)

typedef struct { wchar_t name[64], address[128]; } Server;
static Server g_servers[MAX_SERVERS];
static int g_serverCount;
static wchar_t g_ownName[64];

static UiAction g_pauseInitNext, g_pauseUpdateNext, g_videoResetNext;
static void *g_pausePage, *g_padSeen, *g_page;          // g_page: the page of ours that is open (compared only)
static int g_padHeld = 1, g_menuReady, g_canStartOnline, g_canStartRoadTrip, g_pageKind, g_next, g_pageHeld = 1;
static int g_joinRoadTrip;   // the join that is under way is a Road Trip's
static int g_serverPage = -1;   // the server page's server: its index in the list, or -1 for this PC's own
// The game's own online tiles (Social tab: Freie Fahrt Online, Online-Autotour, and the private ones) open our server
// list for that kind of session: 0 none (F12: A on a server opens its page), 1 free roam, 2 Road Trip.
static int g_pickKind;
static void fire_transition(void *page, void *id);
static void clip_text(wchar_t *out, int n);
static wchar_t g_clipAddress[128];   // an address on the clipboard that isn't in the list yet (the list's "New:" row)
static int g_rowKind[MAX_ROWS], g_rowServer[MAX_ROWS], g_rows;
static wchar_t g_value[MAX_ROWS][400];                  // what each row shows on its right
static void *g_items[MAX_ROWS];                         // ... as the game's text list
static UiProperty g_props[2 * MAX_ROWS];                // Fh2RowN (int, always 0) and Fh2ItemsN (that list)
static UiLink g_links[2 * MAX_ROWS];
static char g_propNames[2 * MAX_ROWS][16];
static wchar_t g_mediaRoot[MAX_PATH], g_scenes[MAX_PATH];
static LONG g_pageSeq;
static int g_editIndex = -1, g_deleteArmed = -1, g_startOwn;
static wchar_t g_editName[64], g_editAddress[128], g_flash[MAX_ROWS][96];
static ULONGLONG g_flashUntil[MAX_ROWS];
static void *g_hiddenPause, *g_pauseVisibility, *g_pauseOpacity;
static int g_pauseFade; static ULONGLONG g_pauseFadeAt; static float g_pauseAlpha, g_pauseFadeFrom, g_pauseSavedAlpha;

static void ui_release(void *p) {
  if (p && InterlockedDecrement((volatile LONG *)((unsigned char *)p + 0x10)) == 0) ((UiAction)(g_game + UI_DELETE))(p);
}

static int ui_german(void) {
  unsigned char *manager = *(void **)(g_game + UI_LANGUAGE);
  if (!manager) return 1;
  const unsigned char *name = manager + 0x30;
  size_t count = *(const size_t *)(name + 16), cap = *(const size_t *)(name + 24);
  return cap == 15 && count == 2 && !_strnicmp((const char *)name, "DE", 2);
}
#define TR(de, en) (ui_german() ? (de) : (en))

// ---- the server list ([servers] S1..S16 = name|address, [online] HostName) ------------------------------------------

static void servers_save(void) {
  for (int i = 0; i < MAX_SERVERS; i++) {
    wchar_t key[8], value[200]; _snwprintf(key, 8, L"S%d", i + 1);
    if (i < g_serverCount) _snwprintf(value, 200, L"%ls|%ls", g_servers[i].name, g_servers[i].address);
    WritePrivateProfileStringW(L"servers", key, i < g_serverCount ? value : NULL, g_ini);
  }
  WritePrivateProfileStringW(L"online", L"HostName", g_ownName, g_ini);
}

static void servers_load(void) {
  g_serverCount = 0;
  for (int i = 0; i < 32 && g_serverCount < MAX_SERVERS; i++) {
    wchar_t key[8], value[200]; _snwprintf(key, 8, L"S%d", i + 1);
    GetPrivateProfileStringW(L"servers", key, L"", value, 200, g_ini);
    if (!value[0]) continue;
    Server *s = &g_servers[g_serverCount];
    wchar_t *bar = wcschr(value, L'|');
    if (bar) { *bar = 0; wcsncpy(s->name, value, 63); wcsncpy(s->address, bar + 1, 127); }
    else { wcsncpy(s->address, value, 127); wcsncpy(s->name, value, 63); }
    s->name[63] = 0; s->address[127] = 0;
    if (!_wcsicmp(s->name, s->address)) {   // saved before names were shortened: the address's first part
      wchar_t *cut = wcschr(s->name, L'.'); if (!cut) cut = wcschr(s->name, L':');
      if (cut && cut != s->name) *cut = 0;
    }
    g_serverCount++;
  }
  GetPrivateProfileStringW(L"online", L"HostName", L"", g_ownName, 64, g_ini);
  if (!g_ownName[0]) wcscpy(g_ownName, TR(L"Mein Server", L"My server"));
  if (GetPrivateProfileIntW(L"online", L"ListVersion", 0, g_ini) < 3) {   // the server used before this list
    int known = !g_lastJoin[0] || (g_hostAddress[0] && !_wcsicmp(g_lastJoin, g_hostAddress));
    for (int i = 0; i < g_serverCount; i++) if (!_wcsicmp(g_servers[i].address, g_lastJoin)) known = 1;
    if (!known && g_serverCount < MAX_SERVERS) {
      Server *s = &g_servers[g_serverCount++];
      wcsncpy(s->name, TR(L"Zuletzt gespielt", L"Last played"), 63); wcsncpy(s->address, g_lastJoin, 127);
    }
    WritePrivateProfileStringW(L"online", L"ListVersion", L"3", g_ini);
    servers_save();
  }
}

// Hosting was set up on this PC (playit claimed, the tunnel made): its address is known.
static int host_set_up(void) { return g_hostAddress[0] != 0; }
static int g_hostPageSetUp;

// ---- the game's text lists and our properties ---------------------------------------------------------------------

static void *make_items(const wchar_t *text) {
  void *type = ((void *(*)(void *))(g_game + COLL_TYPE))(NULL);
  void *items = ((void *(*)(size_t, void *))(g_game + COLL_ALLOCATE))(0x58, type);
  if (!items) return NULL;
  ((UiAction)(g_game + COLL_INIT))(items);
  static const unsigned vtables[] = { 0x2db73f8, 0x2db7470, 0x2db74d0, 0x2db74e8, 0x2db7508 };
  static const unsigned offsets[] = { 0, 0x30, 0x38, 0x40, 0x48 };
  for (unsigned i = 0; i < 5; ++i) *(void **)((unsigned char *)items + offsets[i]) = g_game + vtables[i];
  void *label = NULL;
  ((void **(*)(void **, const wchar_t *))(g_game + UI_MAKE_STRING))(&label, text && *text ? text : L" ");
  if (!label) { ui_release(items); return NULL; }
  ((void (*)(void *, int, void *))(g_game + COLL_INSERT))(items, 0, label);
  ui_release(label);
  return items;
}

// Row i shows `text` on its right; the open page is told when it changes.
static void row_value(int i, const wchar_t *text, int notify) {
  if (i < 0 || i >= MAX_ROWS) return;
  if (g_items[i] && !wcscmp(g_value[i], text)) return;
  void *items = make_items(text);
  if (!items) return;
  wcsncpy(g_value[i], text, 399); g_value[i][399] = 0;
  void *old = g_items[i]; g_items[i] = items; ui_release(old);
  if (notify && g_page) ((void (*)(void *, void *))(g_game + PROP_CHANGED))(g_page, &g_props[MAX_ROWS + i]);
}

static int prop_index(UiProperty *p) { return (int)(p - g_props); }
static void **get_row(void **out, UiProperty *p, void *page) { (void)p; (void)page; int zero = 0; *out = NULL; return ((void **(*)(void **, const void *))(g_game + PROP_BOX_INT))(out, &zero); }
static void set_row(UiProperty *p, void *page, void *boxed) { (void)boxed; if (page) ((void (*)(void *, void *))(g_game + PROP_CHANGED))(page, p); }
static void **get_items(void **out, UiProperty *p, void *page) {
  (void)page;
  int i = prop_index(p) - MAX_ROWS;
  *out = i >= 0 && i < MAX_ROWS ? g_items[i] : NULL;
  if (*out) InterlockedIncrement((volatile LONG *)((unsigned char *)*out + 0x10));
  return out;
}

static int code_is(uint32_t rva, const char *bytes, size_t n) { return !memcmp(g_game + rva, bytes, n); }

static int menu_properties(void) {
  if (!code_is(PROP_REGISTER, "\x48\x8b\x41\x40\x48\x89\x42\x08\x48\x89\x51\x40\xc3", 13) ||
      !code_is(PROP_CHANGED, "\x40\x57\x48\x83\xec\x60\x48\xc7\x44\x24\x20\xfe", 12) ||
      !code_is(PROP_BOX_INT, "\x40\x53\x48\x83\xec\x30\x48\x8b\xd9\xc7\x44\x24", 12) ||
      !code_is(PROP_OBJECT_INIT, "\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x20\x48\x8d", 12) ||
      !code_is(PROP_TYPE_INIT, "\x40\x53\x48\x81\xec\xd0\x00\x00\x00\x48\xc7\x44\x24\x20\xfe\xff", 16) ||
      !code_is(PROP_INT_TEMPLATE, "\x40\x57\x48\x83\xec\x30\x48\xc7\x44\x24\x20\xfe\xff\xff\xff\x48", 16) ||
      !code_is(PROP_LIST_TEMPLATE, "\x40\x57\x48\x83\xec\x30\x48\xc7\x44\x24\x20\xfe\xff\xff\xff\x48", 16)) {
    logf("menu: unexpected game code; no Horizon Connect pages");
    return 0;
  }
  ((void (*)(void))(g_game + PROP_TYPE_INIT))();
  UiProperty *ti = ((UiProperty *(*)(void))(g_game + PROP_INT_TEMPLATE))();
  UiProperty *tl = ((UiProperty *(*)(void))(g_game + PROP_LIST_TEMPLATE))();
  if (!ti || !ti->vtable || !ti->name || strcmp(ti->name, "Subtitles") || !ti->type ||
      !tl || !tl->vtable || !tl->name || strcmp(tl->name, "OnOffOptions") || !tl->type) { logf("menu: the property templates looked wrong"); return 0; }
  for (int i = 0; i < 2 * MAX_ROWS; i++) {
    UiProperty *p = &g_props[i], *t = i < MAX_ROWS ? ti : tl;
    ((void (*)(void *))(g_game + PROP_OBJECT_INIT))(p);
    p->vtable = t->vtable;
    memcpy((unsigned char *)p + 0x28, (unsigned char *)t + 0x28, 0x30);
    snprintf(g_propNames[i], sizeof g_propNames[i], i < MAX_ROWS ? "Fh2Row%d" : "Fh2Items%d", i % MAX_ROWS);
    p->name = g_propNames[i];
    p->getter = i < MAX_ROWS ? (void *)get_row : (void *)get_items;
    p->setter = i < MAX_ROWS ? (void *)set_row : NULL;
    g_links[i].property = p; g_links[i].next = NULL;
    ((void (*)(void *, UiLink *))(g_game + PROP_REGISTER))(g_game + PROP_REGISTRY, &g_links[i]);
  }
  for (int i = 0; i < MAX_ROWS; i++) row_value(i, L" ", 0);
  return 1;
}

// ---- page text ----------------------------------------------------------------------------------------------------

// Text for a XAML attribute: XML's special characters as entities, other control characters left out (they make the
// page invalid), and a leading "{" escaped with "{}" (XAML would read it as a markup extension, e.g. a server name
// "{Binding ...}").
static void xml_escape(const wchar_t *in, wchar_t *out, int len) {
  int n = 0;
  if (*in == L'{' && len > 3) { out[n++] = L'{'; out[n++] = L'}'; }
  for (; *in && n < len - 8; in++) {
    const wchar_t *r = *in == L'&' ? L"&amp;" : *in == L'<' ? L"&lt;" : *in == L'>' ? L"&gt;" : *in == L'"' ? L"&quot;" : *in == L'\n' ? L"&#10;" : NULL;
    if (r) { wcscpy(out + n, r); n += (int)wcslen(r); }
    else if (*in >= 0x20 && *in != 0x7F && !(*in >= 0xFFFE)) out[n++] = *in;
  }
  out[n] = 0;
}

typedef struct { wchar_t *buf; size_t len, cap; } WBuf;
static void wb(WBuf *b, const wchar_t *fmt, ...) {
  va_list ap; va_start(ap, fmt);
  int n = _vsnwprintf(b->buf + b->len, b->cap - b->len, fmt, ap);
  va_end(ap);
  if (n > 0) b->len += (size_t)n;
}

typedef struct { int kind, server, wide; wchar_t label[96], help[600], icon[96]; } RowSpec;   // wide: a 2-wide tile

// How the page is laid out: rows (the settings list) or tiles side by side (as the pause menu's: the game's own
// tile styles from Shared_TiledMenus.xaml, an icon or picture each, the live status at the bottom of each tile).
enum { LAYOUT_ROWS, LAYOUT_TILES, LAYOUT_PICTURES, LAYOUT_GUIDE, LAYOUT_GRID };
#define GRID_COLS 6   // LAYOUT_GRID: small square tiles, 6 to a row (the pause menu's own grid), 2 rows
static int g_layout;
#define TILE_ICON(name) L"/ForzaUI;component/Textures/Anthem/Icons/PauseMenu/" name L".png"
#define TILE_PICTURE(name) L"/ForzaUI;component/Textures/Anthem/PauseMenuTileBackgrounds/" name L".png"

// The tiles: a horizontal list (CommonListBox, as the game's A_GenericMenu) of ListBoxItems in the game's tile look
// (background, shadow and selection bar of A_Style_ListBoxItem_GenericMenu), each with its icon or picture, its
// heading and its live status - a SpinnerControl bound like a row's value (Fh2ItemsN), drawn as text only.
static void write_tiles(WBuf *b, const wchar_t *title, const RowSpec *rows, int count) {
  int pictures = g_layout == LAYOUT_PICTURES;
  int guide = g_layout == LAYOUT_GUIDE, grid = g_layout == LAYOUT_GRID;
  int w = pictures ? 520 : guide ? 806 : 268, h = pictures ? 300 : guide ? 340 : grid ? 268 : 380;
  int across = 0;   // the width the tiles take
  for (int i = 0; i < count; i++) across += (rows[i].wide ? 2 * w + 8 : w) + 8;
  if (grid) across = (count < GRID_COLS ? count : GRID_COLS) * (w + 8);
  across = across - 8 > 806 ? across - 8 : 806;
  wb(b, L" Style=\"{StaticResource A_Style_ContentControl_DefaultButtonBar}\"/></ContentControl>\r\n"
        L"<Border Style=\"{StaticResource A_Style_Border_ScenePadding}\" SnapsToDevicePixels=\"True\" UseLayoutRounding=\"True\"><Grid x:Name=\"LayoutRoot\">\r\n"
        L"<Grid.Resources>\r\n"
        L"<ControlTemplate x:Key=\"Fh2Count\" TargetType=\"local:SpinnerControl\"><local:FZTextBlock Text=\"{Binding SelectedItem, RelativeSource={RelativeSource TemplatedParent}}\" Style=\"{StaticResource A_Style_FZTextBlock_Heading_Small}\" Color=\"{StaticResource A_Color_Tile_Selected}\" HorizontalAlignment=\"Left\"/></ControlTemplate>\r\n"
        L"<ControlTemplate x:Key=\"Fh2Status\" TargetType=\"local:SpinnerControl\"><local:FZTextBlock Text=\"{Binding SelectedItem, RelativeSource={RelativeSource TemplatedParent}}\" Style=\"{StaticResource A_Style_FZTextBlock_TileText}\" Color=\"%ls\" TextWrapping=\"Wrap\" HorizontalAlignment=\"Left\"/></ControlTemplate>\r\n"
        L"<Style x:Key=\"Fh2Tile\" TargetType=\"ListBoxItem\" BasedOn=\"{StaticResource A_Style_ListBoxItem_GenericMenu}\"><Setter Property=\"Template\"><Setter.Value><ControlTemplate TargetType=\"ListBoxItem\">"
        L"<Grid Width=\"%d\" Height=\"%d\" Margin=\"%ls\" Style=\"{StaticResource A_Style_FrameworkElement_DefaultTransition}\">"
        L"<local:FZMaterial Style=\"{StaticResource A_Style_FZMaterial_GenericMenuShadow}\"/><local:FZMaterial Color=\"{StaticResource A_Color_Tile_Background}\"/>"
        L"<ContentPresenter/><local:FZMaterial Style=\"{StaticResource A_Style_FZMaterial_GenericMenuSelectionBar}\"/></Grid>"
        L"</ControlTemplate></Setter.Value></Setter></Style>\r\n"
        L"<Style x:Key=\"Fh2TileWide\" TargetType=\"ListBoxItem\" BasedOn=\"{StaticResource A_Style_ListBoxItem_GenericMenu}\"><Setter Property=\"Template\"><Setter.Value><ControlTemplate TargetType=\"ListBoxItem\">"
        L"<Grid Width=\"%d\" Height=\"%d\" Margin=\"4,0\" Style=\"{StaticResource A_Style_FrameworkElement_DefaultTransition}\">"
        L"<local:FZMaterial Style=\"{StaticResource A_Style_FZMaterial_GenericMenuShadow}\"/><local:FZMaterial Color=\"{StaticResource A_Color_Tile_Background}\"/>"
        L"<ContentPresenter/><local:FZMaterial Style=\"{StaticResource A_Style_FZMaterial_GenericMenuSelectionBar}\"/></Grid>"
        L"</ControlTemplate></Setter.Value></Setter></Style>\r\n"
        L"</Grid.Resources>\r\n"
        L"<ContentControl Style=\"{StaticResource A_Style_ContentControl_ScreenTilt}\" Focusable=\"False\"><StackPanel Name=\"BasicOptions\" VerticalAlignment=\"Center\" HorizontalAlignment=\"Center\">\r\n"
        L"<StackPanel Orientation=\"Horizontal\" Margin=\"4,0,0,10\" Style=\"{StaticResource A_Style_FrameworkElement_DefaultTransition_0}\"><ContentControl Tag=\"{x:Null}\" Content=\"%ls\" Style=\"{StaticResource A_Style_ContentControl_ScreenTitleBlock}\" Focusable=\"False\"/></StackPanel>\r\n"
        L"<local:CommonListBox x:Name=\"OptionsList\" Style=\"{StaticResource A_Style_ListBox_GenericMenu}\" ItemContainerStyle=\"{StaticResource Fh2Tile}\" HorizontalAlignment=\"Left\" local:UIPageTransitionManager.TransitionIndex=\"0\">\r\n",
     pictures ? L"{StaticResource A_Color_Tile_Background}" : L"{StaticResource A_Color_Tile_BodyText}", w, h, grid ? L"4,0,4,8" : L"4,0", 2 * w + 8, h, title);
  if (grid)   // the game's own grid lists (A_ColorSelect): a WrapPanel as the items host; it moves the focus in 2D
    wb(b, L"<local:CommonListBox.Template><ControlTemplate TargetType=\"{x:Type local:CommonListBox}\"><WrapPanel IsItemsHost=\"True\" Orientation=\"Horizontal\" Width=\"%d\" HorizontalAlignment=\"Left\"/></ControlTemplate></local:CommonListBox.Template>\r\n",
       GRID_COLS * (w + 8));
  for (int i = 0; i < count; i++) {
    wchar_t l[300], ic[200]; xml_escape(rows[i].label, l, 300); xml_escape(rows[i].icon, ic, 200);
    wb(b, L"<ListBoxItem%ls%ls Tag=\"{StaticResource Fh2Tag%d}\"><Grid>", i ? L"" : L" x:Name=\"FirstItem\"",
       rows[i].wide ? L" Style=\"{StaticResource Fh2TileWide}\"" : L"", i);
    if (pictures) {
      wb(b, L"<local:FZMaterial ImageSource=\"%ls\" HorizontalAlignment=\"Stretch\" VerticalAlignment=\"Stretch\" StretchDirection=\"Both\"/>"
            L"<StackPanel Margin=\"{StaticResource A_Thickness_TilePadding}\"><local:FZTextBlock Text=\"%ls\" Style=\"{StaticResource A_Style_FZTextBlock_TileTitle}\" Color=\"{StaticResource A_Color_Tile_Background}\" HorizontalAlignment=\"Left\"/></StackPanel>",
         ic, l);
    } else if (ic[0]) {
      wb(b, L"<local:FZMaterial ImageSource=\"%ls\" Width=\"%d\" Height=\"%d\" HorizontalAlignment=\"Right\" VerticalAlignment=\"%ls\" Margin=\"0,20,20,%d\" Opacity=\"%ls\"/>",
         ic, grid ? 96 : 128, grid ? 96 : 128, grid ? L"Bottom" : L"Top", grid ? 20 : 0, grid ? L"0.25" : L"0.6");
    }
    if (!pictures)
      wb(b, L"<local:FZTextBlock Text=\"%ls\" Style=\"{StaticResource A_Style_FZTextBlock_TileTitle}\" Margin=\"{StaticResource A_Thickness_TilePadding}\" HorizontalAlignment=\"Left\" VerticalAlignment=\"Top\" MaxWidth=\"%d\"/>",
         l, (rows[i].wide ? 2 * w + 8 : w) - 60);
    wb(b, L"<StackPanel VerticalAlignment=\"Bottom\" Margin=\"%ls\">"
          L"<local:SpinnerControl Focusable=\"False\" IsTabStop=\"False\" SelectedIndex=\"{Binding Fh2Row%d}\" ItemsSource=\"{Binding Fh2Items%d}\" Template=\"{StaticResource Fh2Count}\"/>"
          L"<local:SpinnerControl Focusable=\"False\" IsTabStop=\"False\" SelectedIndex=\"{Binding Fh2Row%d}\" ItemsSource=\"{Binding Fh2Items%d}\" Template=\"{StaticResource Fh2Status}\"/>"
          L"</StackPanel></Grid></ListBoxItem>\r\n", grid ? L"24,0,20,20" : L"30,0,24,30", COUNT_ROW(i), COUNT_ROW(i), i, i);
  }
  wb(b, L"</local:CommonListBox>\r\n"
        L"<ContentControl Content=\"{Binding Tag.Description}\" DataContext=\"{Binding SelectedItem, ElementName=OptionsList}\" Height=\"130\" Width=\"%d\" HorizontalAlignment=\"Left\" Margin=\"4,24,0,0\" Template=\"{StaticResource A_ControlTemplate_DescriptionPanelContent}\"/>\r\n"
        L"</StackPanel></ContentControl></Grid></Border><local:FZMaterial x:Name=\"Fader\" Color=\"Black\" Opacity=\"0\"/></Grid></Page>\r\n",
     across);
}

// Writes Anthem\HorizonConnect_<n>.xaml: a title, the rows (or tiles), the footer prompts and the description panel.
static int write_page(LONG n, const wchar_t *title, const RowSpec *rows, int count, const wchar_t *a, const wchar_t *x, const wchar_t *y) {
  WBuf b = { malloc(200000 * sizeof(wchar_t)), 0, 200000 };
  if (!b.buf) return 0;
  // EO:StandaloneOptionsPage keeps Extra Options' Video rows out; the TimeLockEnabled text keeps EO Weather Control's out.
  wb(&b, L"<!-- EO:StandaloneOptionsPage -->\r\n<!-- Horizon Connect page; not a Video page: {Binding TimeLockEnabled} -->\r\n");
  wb(&b, L"<Page xmlns:local=\"clr-namespace:ForzaUI\" xmlns:System=\"clr-namespace:System;assembly=mscorlib\" xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\" xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\" x:Class=\"ForzaUI.A_VideoOptions\" Grid.IsSharedSizeScope=\"True\" Style=\"{DynamicResource A_Style_Page_Generic}\" DataContext=\"{Binding RelativeSource={RelativeSource Self}}\">\r\n"
             L"<local:UIPageTransitionManager.TransitionManager><local:UIPageTransitionManager DurationSpread=\"{StaticResource A_Duration_Transition_Spread}\" TransitionDelay=\"{StaticResource A_Duration_Transition_Delay}\"/></local:UIPageTransitionManager.TransitionManager>\r\n"
             L"<Page.Resources><ResourceDictionary>\r\n");
  for (int i = 0; i < count; i++) {
    wchar_t h[300], d[1400];
    xml_escape(rows[i].label, h, 300); xml_escape(rows[i].help, d, 1400);
    wb(&b, L"<local:TileMenuDataItem x:Key=\"Fh2Tag%d\" Heading=\"%ls\" Description=\"%ls\"/>\r\n", i, h, d);
  }
  wchar_t te[200], ae[100], xe[100], ye[100];
  xml_escape(title, te, 200); xml_escape(a, ae, 100); xml_escape(x ? x : L"", xe, 100); xml_escape(y ? y : L"", ye, 100);
  wb(&b, L"</ResourceDictionary></Page.Resources>\r\n"
         L"<Grid><ContentControl x:Name=\"TopBar\" Style=\"{StaticResource A_Style_PlayerBar}\"/>\r\n"
         L"<ContentControl x:Name=\"BottomBar\" Style=\"{StaticResource A_Style_ButtonBar}\"><ContentControl x:Name=\"DefaultHelpPanel\" local:ControllerButtonPanel.ADescription=\"%ls\" local:ControllerButtonPanel.BDescription=\"{local:Loc HelpButtons.IDS_Back}\"",
     ae);
  if (x) wb(&b, L" local:ControllerButtonPanel.XDescription=\"%ls\"", xe);
  if (y) wb(&b, L" local:ControllerButtonPanel.YDescription=\"%ls\"", ye);
  if (g_layout != LAYOUT_ROWS) { write_tiles(&b, te, rows, count); goto save; }
  int height = 55 * (count < 9 ? count : 9);
  wb(&b, L" Style=\"{StaticResource A_Style_ContentControl_DefaultButtonBar}\"/></ContentControl>\r\n"
         L"<Border Style=\"{StaticResource A_Style_Border_ScenePadding}\" SnapsToDevicePixels=\"True\" UseLayoutRounding=\"True\"><Grid x:Name=\"LayoutRoot\">\r\n"
         L"<ContentControl Style=\"{StaticResource A_Style_ContentControl_ScreenTilt}\" Margin=\"0,-60,0,0\" Focusable=\"False\"><StackPanel Name=\"BasicOptions\" VerticalAlignment=\"Center\" HorizontalAlignment=\"Center\">\r\n"
         L"<StackPanel Orientation=\"Horizontal\" Margin=\"0,0,0,6\" Style=\"{StaticResource A_Style_FrameworkElement_DefaultTransition_0}\"><ContentControl Tag=\"{x:Null}\" Content=\"%ls\" Style=\"{StaticResource A_Style_ContentControl_ScreenTitleBlock}\" Focusable=\"False\"/></StackPanel>\r\n"
         L"<StackPanel Width=\"806\" Style=\"{StaticResource A_Style_FrameworkElement_DefaultTransition_0}\"><Grid local:UIPageTransitionManager.TransitionIndex=\"0\"><local:FZMaterial Color=\"{StaticResource A_Color_TileSelected_Text}\"><local:CommonListBox x:Name=\"OptionsList\" Style=\"{StaticResource A_Style_ListBox_List_Default}\" ItemContainerStyle=\"{StaticResource A_Style_ListBoxItem_List_Default}\" Width=\"806\" Height=\"%d\">\r\n",
     te, height);
  for (int i = 0; i < count; i++) {
    wchar_t l[300]; xml_escape(rows[i].label, l, 300);
    wb(&b, L"<local:SpinnerControl%ls Label=\"%ls\" Tag=\"{StaticResource Fh2Tag%d}\" SelectedIndex=\"{Binding Fh2Row%d}\" ItemsSource=\"{Binding Fh2Items%d}\" Style=\"{StaticResource A_Style_SpinnerControl_Default}\"/>\r\n",
       i ? L"" : L" x:Name=\"FirstItem\"", l, i, i, i);
  }
  wb(&b, L"</local:CommonListBox></local:FZMaterial></Grid><local:FZMaterialGlassCapture/>\r\n"
         L"<ContentControl Content=\"{Binding Tag.Description}\" DataContext=\"{Binding SelectedItem, ElementName=OptionsList}\" Height=\"130\" Width=\"806\" Template=\"{StaticResource A_ControlTemplate_DescriptionPanelContent}\"/>\r\n"
         L"</StackPanel></StackPanel></ContentControl></Grid></Border><local:FZMaterial x:Name=\"Fader\" Color=\"Black\" Opacity=\"0\"/></Grid></Page>\r\n");
save:;
  int bytes = WideCharToMultiByte(CP_UTF8, 0, b.buf, (int)b.len, NULL, 0, NULL, NULL);
  char *utf8 = malloc((size_t)bytes + 3);
  int ok = 0;
  if (utf8) {
    utf8[0] = (char)0xEF; utf8[1] = (char)0xBB; utf8[2] = (char)0xBF;   // UTF-8 with a BOM, as the game reads it
    WideCharToMultiByte(CP_UTF8, 0, b.buf, (int)b.len, utf8 + 3, bytes, NULL, NULL);
    wchar_t path[MAX_PATH]; _snwprintf(path, MAX_PATH, L"%ls\\HorizonConnect_%ld.xaml", g_scenes, n);
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f != INVALID_HANDLE_VALUE) { DWORD put; ok = WriteFile(f, utf8, (DWORD)bytes + 3, &put, NULL); CloseHandle(f); }
    free(utf8);
  }
  free(b.buf);
  if (!ok) logf("menu: the page text couldn't be written to %ls", g_scenes);
  return ok;
}

// ---- is a server up? (its relay answers "FH2O?" with "FH2O!{players, max}"; relay.py since 0.4) ----------

enum { PING_UNKNOWN, PING_CHECKING, PING_UP, PING_DOWN };
typedef struct {
  wchar_t address[128]; volatile LONG state, players, max, roadtrip, stage, event;
  wchar_t names[120], tripNames[120];   // who is in the free roam / on the Road Trip (since 1.4)
} Ping;
static Ping g_ping[MAX_SERVERS + 1];      // the list's servers, and [MAX_SERVERS] = this PC's own
static volatile LONG g_pingBusy;
static ULONGLONG g_pingAt;

static Ping *ping_for(const wchar_t *address) {
  for (int i = 0; i <= MAX_SERVERS; i++) if (g_ping[i].address[0] && !_wcsicmp(g_ping[i].address, address)) return &g_ping[i];
  return NULL;
}

// The gamertags of a JSON list of strings "key":["a","b"] (json.dumps with ensure_ascii: \uXXXX escapes), comma-joined.
static void json_names(const char *buf, const char *key, wchar_t *out, int n) {
  int k = 0; out[0] = 0;
  const char *p = strstr(buf, key);
  if (!p || !(p = strchr(p, '[')) ) return;
  p++;
  while (*p && *p != ']' && k < n - 4) {
    if (*p != '"') { p++; continue; }
    p++;
    if (k) { out[k++] = L','; out[k++] = L' '; }
    while (*p && *p != '"' && k < n - 2) {
      if (*p == '\\' && p[1] == 'u' && p[2] && p[3] && p[4] && p[5]) { char h[5] = { p[2], p[3], p[4], p[5], 0 }; out[k++] = (wchar_t)strtol(h, NULL, 16); p += 6; }
      else if (*p == '\\' && p[1]) { out[k++] = (wchar_t)(unsigned char)p[1]; p += 2; }
      else out[k++] = (wchar_t)(unsigned char)*p++;
    }
    if (*p == '"') p++;
  }
  out[k] = 0;
}

static DWORD WINAPI ping_thread(LPVOID unused) {
  (void)unused;
  WSADATA wd; WSAStartup(MAKEWORD(2, 2), &wd);
  SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  struct sockaddr_in to[MAX_SERVERS + 1]; int have[MAX_SERVERS + 1] = { 0 };
  if (s != INVALID_SOCKET) {
    struct sockaddr_in any = { 0 }; any.sin_family = AF_INET; bind(s, (struct sockaddr *)&any, sizeof any);
    for (int i = 0; i <= MAX_SERVERS; i++) {
      wchar_t host[256]; int port;
      if (!g_ping[i].address[0] || !parse_address(g_ping[i].address, host, 256, &port)) continue;
      ADDRINFOW hints = { 0 }, *ai = NULL; hints.ai_family = AF_INET; hints.ai_socktype = SOCK_DGRAM;
      if (GetAddrInfoW(host, NULL, &hints, &ai) || !ai) { InterlockedExchange(&g_ping[i].state, PING_DOWN); continue; }
      to[i] = *(struct sockaddr_in *)ai->ai_addr; to[i].sin_port = htons((u_short)port); FreeAddrInfoW(ai);
      have[i] = 1;
      sendto(s, "FH2O?", 5, 0, (struct sockaddr *)&to[i], sizeof to[i]);
    }
    int answered[MAX_SERVERS + 1] = { 0 };
    ULONGLONG until = GetTickCount64() + 2000;
    for (;;) {
      ULONGLONG now = GetTickCount64(); if (now >= until) break;
      fd_set fs; FD_ZERO(&fs); FD_SET(s, &fs);
      struct timeval tv = { 0, (long)((until - now) * 1000) };
      if (select(0, &fs, NULL, NULL, &tv) <= 0) break;
      char buf[2048]; struct sockaddr_in from; int fl = sizeof from;
      int n = recvfrom(s, buf, sizeof buf - 1, 0, (struct sockaddr *)&from, &fl);
      if (n < 5 || memcmp(buf, "FH2O!", 5)) continue;
      buf[n] = 0;
      for (int i = 0; i <= MAX_SERVERS; i++) {
        if (!have[i] || answered[i] || to[i].sin_addr.s_addr != from.sin_addr.s_addr || to[i].sin_port != from.sin_port) continue;
        int players = 0, max = 0, roadtrip = -1; const char *p;   // roadtrip: -1 = a server without Road Trips (before 1.4)
        if ((p = strstr(buf, "\"players\":"))) players = atoi(p + 10);
        if ((p = strstr(buf, "\"max\":"))) max = atoi(p + 6);
        if ((p = strstr(buf, "\"roadtrip\":"))) roadtrip = atoi(p + 11);
        InterlockedExchange(&g_ping[i].players, players); InterlockedExchange(&g_ping[i].max, max);
        InterlockedExchange(&g_ping[i].roadtrip, roadtrip);
        int stage = -1, event = 0;
        if ((p = strstr(buf, "\"stage\":"))) stage = atoi(p + 8);
        if ((p = strstr(buf, "\"event\":"))) event = atoi(p + 8);
        InterlockedExchange(&g_ping[i].stage, stage); InterlockedExchange(&g_ping[i].event, event);
        json_names(buf, "\"names\":", g_ping[i].names, 120);
        json_names(buf, "\"trip\":", g_ping[i].tripNames, 120);
        InterlockedExchange(&g_ping[i].state, PING_UP); answered[i] = 1;
      }
    }
    for (int i = 0; i <= MAX_SERVERS; i++) if (have[i] && !answered[i]) InterlockedExchange(&g_ping[i].state, PING_DOWN);
    closesocket(s);
  }
  InterlockedExchange(&g_pingBusy, 0);
  return 0;
}

// Asks every listed server (and this PC's own) whether it is up; at most every 5 s, in the background.
static void ping_servers(void) {
  if (GetTickCount64() - g_pingAt < 5000 || InterlockedCompareExchange(&g_pingBusy, 1, 0)) return;
  g_pingAt = GetTickCount64();
  for (int i = 0; i < MAX_SERVERS; i++) {
    const wchar_t *a = i < g_serverCount ? g_servers[i].address : L"";
    if (wcscmp(g_ping[i].address, a)) { wcsncpy(g_ping[i].address, a, 127); InterlockedExchange(&g_ping[i].state, a[0] ? PING_CHECKING : PING_UNKNOWN); }
  }
  _snwprintf(g_ping[MAX_SERVERS].address, 128, L"127.0.0.1:%d", g_localPort);
  HANDLE t = CreateThread(NULL, 0, ping_thread, NULL, 0, NULL);
  if (t) CloseHandle(t); else InterlockedExchange(&g_pingBusy, 0);
}

static int ping_known(const Ping *p, wchar_t *out, int n) {
  if (!p || p->state == PING_UNKNOWN || p->state == PING_CHECKING) { _snwprintf(out, n, L"%ls", TR(L"wird geprüft …", L"checking…")); return 0; }
  if (p->state == PING_DOWN) { _snwprintf(out, n, L"%ls", TR(L"nicht erreichbar", L"can't be reached")); return 0; }
  return 1;
}

// The Road Trip on a server: who is on it and where they are in the loop.
static void roadtrip_text(const Ping *p, wchar_t *out, int n) {
  if (!ping_known(p, out, n)) return;
  if (p->roadtrip < 0) { _snwprintf(out, n, L"%ls", TR(L"Host braucht Horizon Connect 1.4", L"host needs Horizon Connect 1.4")); return; }
  if (p->roadtrip == 0) { _snwprintf(out, n, L"%ls", TR(L"keine Autotour · A: neue starten", L"no Road Trip · A: start one")); return; }
  wchar_t where[64];
  switch (p->stage) {
  case 0: case 1: _snwprintf(where, 64, L"%ls", TR(L"Abstimmung", L"voting")); break;
  case 2: _snwprintf(where, 64, L"%ls", TR(L"Autowahl", L"car select")); break;
  case 4: case 5: _snwprintf(where, 64, TR(L"Fahrt zu Event %ld", L"driving to event %ld"), p->event); break;
  case 6: _snwprintf(where, 64, TR(L"Event %ld gleich", L"event %ld soon"), p->event); break;
  case 7: _snwprintf(where, 64, TR(L"Event %ld läuft", L"event %ld running"), p->event); break;
  case 8: _snwprintf(where, 64, TR(L"nach Event %ld", L"after event %ld"), p->event); break;
  default: where[0] = 0;
  }
  if (p->tripNames[0] && g_pageTiles) _snwprintf(out, n, L"%ls\n%ls", p->tripNames, where);
  else if (p->tripNames[0]) _snwprintf(out, n, L"%ls%ls%ls", where, where[0] ? L" · " : L"", p->tripNames);
  else _snwprintf(out, n, TR(L"%ls · %ld Spieler", L"%ls · %ld players"), where, p->roadtrip);
}

// The free roam on a server: who is in it.
static void ping_text(const Ping *p, wchar_t *out, int n) {
  if (!ping_known(p, out, n)) return;
  if (p->players <= 0) _snwprintf(out, n, L"%ls", TR(L"online · noch niemand da", L"online · nobody there yet"));
  else if (p->names[0] && g_pageTiles) _snwprintf(out, n, L"%ls", p->names);   // the tile shows the count above
  else if (p->names[0]) _snwprintf(out, n, L"%ls", p->names);
  else if (p->players == 1) _snwprintf(out, n, L"%ls", TR(L"online · 1 Spieler", L"online · 1 player"));
  else _snwprintf(out, n, TR(L"online · %ld Spieler", L"online · %ld players"), p->players);
}

// This PC's own server: off, starting, or who is on it.
static void own_text(int kind, wchar_t *out, int n);

// ---- what the rows show -------------------------------------------------------------------------------------------

static const wchar_t *flash(int i) { return GetTickCount64() < g_flashUntil[i] ? g_flash[i] : NULL; }
static void say(int i, const wchar_t *text) { wcsncpy(g_flash[i], text, 95); g_flash[i][95] = 0; g_flashUntil[i] = GetTickCount64() + 3000; }

static const wchar_t *host_state_text(void) {
  return g_hostState == 3 ? TR(L"Online", L"Online")
       : g_hostState == 2 ? TR(L"Im Browser bestätigen (Alt+Tab)", L"Confirm in your browser (Alt+Tab)")
       : g_hostState == 1 ? TR(L"Wird gestartet …", L"Starting…")
       : g_hostState == -2 ? TR(L"Agent gelöscht – siehe Server hosten", L"Agent deleted – see Host a server")
       : g_hostState < 0 ? TR(L"Fehlgeschlagen", L"Failed") : TR(L"Offline", L"Offline");
}

static void row_text(int i, wchar_t *out, int n) {
  const wchar_t *f = flash(i);
  if (f) { _snwprintf(out, n, L"%ls", f); return; }
  switch (g_rowKind[i]) {
  case ROW_SETUP: _snwprintf(out, n, L"%ls", g_hostState > 0 || g_hostState < 0 ? host_state_text() : L"›"); break;
  case ROW_AGENTGONE: out[0] = 0; break;
  case ROW_NEWAGENT: _snwprintf(out, n, L"%ls", g_hostState > 0 ? host_state_text() : L"›"); break;
  case ROW_OWN:
    if (g_agentDeleted && g_hostState <= 0) _snwprintf(out, n, L"%ls", TR(L"Agent gelöscht · A: öffnen", L"agent deleted · A: open"));
    else if (!host_set_up()) _snwprintf(out, n, L"%ls", g_hostState != 0 ? host_state_text() : TR(L"noch nicht eingerichtet\nA: einrichten", L"not set up yet\nA: set up"));
    else { own_text(g_pickKind, out, n - 30); _snwprintf(out + wcslen(out), n - wcslen(out), L"\n%ls", TR(L"A: Einstellungen", L"A: settings")); }
    break;
  case ROW_HOSTJOIN:
    if (g_hostState == 3) own_text(g_pickKind, out, n);
    else _snwprintf(out, n, L"%ls", g_hostState > 0 ? host_state_text() : TR(L"startet deinen Server", L"starts your server"));
    break;
  case ROW_KIND: out[0] = 0; break;
  case ROW_INTRO: _snwprintf(out, n, L"%ls", g_introNote[i]); break;
  case ROW_HOSTMENU:
    if (g_agentDeleted && g_hostState <= 0) _snwprintf(out, n, L"%ls", TR(L"Agent gelöscht ›", L"agent deleted ›"));
    else if (!host_set_up()) _snwprintf(out, n, L"%ls", TR(L"einrichten ›", L"set up ›"));
    else own_text(1, out, n);
    break;
  case ROW_CLIP: _snwprintf(out, n, L"%ls\n%ls", TR(L"neu · A: beitreten", L"new · A: join"), g_clipAddress); break;
  case ROW_COPYADDR: _snwprintf(out, n, L"%ls", g_rowServer[i] >= 0 && g_rowServer[i] < g_serverCount ? g_servers[g_rowServer[i]].address : L"—"); break;
  case ROW_RENAME: _snwprintf(out, n, L"%ls", g_rowServer[i] >= 0 && g_rowServer[i] < g_serverCount ? g_servers[g_rowServer[i]].name : L"—"); break;
  case ROW_SRVDELETE: _snwprintf(out, n, L"%ls", g_deleteArmed == g_rowServer[i] ? TR(L"Nochmal A = löschen", L"A again = delete") : L"›"); break;
  case ROW_SERVERS: {   // the servers someone is on, one line each; otherwise how many are saved
    int len = 0, shown = 0; out[0] = 0;
    for (int k = 0; k < g_serverCount && shown < 4; k++) {
      const Ping *q = ping_for(g_servers[k].address);
      long there = !q || q->state != PING_UP ? 0 : g_pickKind == 2 ? q->roadtrip : q->players;
      if (there <= 0) continue;
      const wchar_t *who = g_pickKind == 2 ? q->tripNames : q->names;
      int m = who[0] ? _snwprintf(out + len, n - len, L"%ls%ls: %ls", len ? L"\n" : L"", g_servers[k].name, who)
                     : _snwprintf(out + len, n - len, TR(L"%ls%ls: %ld Spieler", L"%ls%ls: %ld players"), len ? L"\n" : L"", g_servers[k].name, there);
      if (m < 0) break;
      len += m; shown++;
    }
    if (!shown) {
      if (!g_serverCount) _snwprintf(out, n, L"%ls", TR(L"noch keine Server gespeichert", L"no servers saved yet"));
      else if (g_serverCount == 1) _snwprintf(out, n, L"%ls", TR(L"1 Server · gerade niemand online", L"1 server · nobody on right now"));
      else _snwprintf(out, n, TR(L"%d Server · gerade niemand online", L"%d servers · nobody on right now"), g_serverCount);
    }
    if (g_serverCount)   // how many are saved (at most MAX_SERVERS)
      len = (int)wcslen(out), _snwprintf(out + len, n - len, TR(L"\nA: alle %d anzeigen", L"\nA: show all %d"), g_serverCount);
    break;
  }
  case ROW_SERVER:
    if (g_deleteArmed == g_rowServer[i]) { _snwprintf(out, n, L"%ls", TR(L"Nochmal Y = entfernen", L"Y again = remove")); break; }
    if (g_pickKind == 2) roadtrip_text(ping_for(g_servers[g_rowServer[i]].address), out, n);
    else ping_text(ping_for(g_servers[g_rowServer[i]].address), out, n);
    break;
  case ROW_FREEROAM:
    if (g_rowServer[i] < 0) own_text(1, out, n); else ping_text(ping_for(g_servers[g_rowServer[i]].address), out, n);
    break;
  case ROW_ROADTRIP:
    if (g_rowServer[i] < 0) own_text(2, out, n); else roadtrip_text(ping_for(g_servers[g_rowServer[i]].address), out, n);
    break;
  case ROW_EMPTY: _snwprintf(out, n, L"%ls", TR(L"A: Adresse eingeben", L"A: enter an address")); break;
  case ROW_ADD: _snwprintf(out, n, L"%ls", TR(L"von Hand", L"by hand")); break;
  case ROW_HOST: case ROW_SAVE: case ROW_CANCEL: _snwprintf(out, n, L">"); break;
  case ROW_DELETE: _snwprintf(out, n, L"%ls", g_deleteArmed == g_editIndex ? TR(L"Nochmal A = löschen", L"A again = delete") : L"›"); break;
  case ROW_NAME: {
    if (g_editName[0]) { _snwprintf(out, n, L"%ls", g_editName); break; }
    wchar_t host[256]; int port;   // what it will be called: the address's first part
    if (g_editAddress[0] && parse_address(g_editAddress, host, 256, &port)) { wchar_t *dot = wcschr(host, L'.'); if (dot && dot != host) *dot = 0; _snwprintf(out, n, L"%ls", host); }
    else _snwprintf(out, n, L"%ls", TR(L"(optional)", L"(optional)"));
    break;
  }
  case ROW_ADDRESS: _snwprintf(out, n, L"%ls", g_editAddress[0] ? g_editAddress : TR(L"A: aus Zwischenablage einfügen", L"A: paste from the clipboard")); break;
  case ROW_STATUS: _snwprintf(out, n, L"%ls", host_state_text()); break;
  case ROW_HOSTADDR: _snwprintf(out, n, L"%ls%ls", g_hostAddress[0] ? g_hostAddress : L"—", g_pageTiles ? TR(L"\nA: kopieren", L"\nA: copy") : L""); break;
  case ROW_HOSTTOGGLE: _snwprintf(out, n, L"%ls", g_hostState == 3 ? TR(L"läuft\nA: beenden", L"running\nA: stop")
                                                 : g_hostState > 0 ? host_state_text() : TR(L"aus\nA: starten", L"off\nA: start")); break;
  case ROW_OWNNAME: _snwprintf(out, n, L"%ls%ls", g_ownName, g_pageTiles ? TR(L"\nA: kopierten Text übernehmen", L"\nA: use the copied text") : L""); break;
  case ROW_UPDATE: _snwprintf(out, n, L"%ls",
                              g_updateState == 1 ? TR(L"Wird installiert …", L"Installing…")
                            : g_updateState == 3 ? TR(L"Wird neu gestartet …", L"Restarting…")
                            : g_updateState == 2 ? TR(L"Fertig – A: Spiel neu starten", L"Done – A: restart the game")
                            : g_updateState < 0 ? TR(L"Fehlgeschlagen – A: Download-Seite", L"Failed – A: download page")
                            : TR(L"A: jetzt aktualisieren", L"A: update now")); break;
  default: _snwprintf(out, n, L" ");
  }
}

static void own_text(int kind, wchar_t *out, int n) {
  if (g_hostState == 3) {
    const Ping *p = &g_ping[MAX_SERVERS];
    if (p->state != PING_UP) _snwprintf(out, n, L"%ls", TR(L"läuft", L"running"));
    else if (kind == 2) roadtrip_text(p, out, n);
    else ping_text(p, out, n);
  } else if (g_hostState > 0) _snwprintf(out, n, L"%ls", host_state_text());
  else _snwprintf(out, n, L"%ls", TR(L"aus", L"off"));
}

// A tile's second line, above its status: how many players there are, big and orange ("2 SPIELER"); empty when nobody.
static void count_text(int i, wchar_t *out, int n) {
  const Ping *p = NULL; int trip = g_pickKind == 2;
  switch (g_rowKind[i]) {
  case ROW_SERVER: p = ping_for(g_servers[g_rowServer[i]].address); break;
  case ROW_OWN: case ROW_HOSTJOIN: if (g_hostState == 3) p = &g_ping[MAX_SERVERS]; break;
  }
  if (g_rowKind[i] == ROW_INTRO) { _snwprintf(out, n, L"%ls", g_introCount); return; }
  if (g_rowKind[i] == ROW_SERVERS) {   // everyone on your servers (in this kind of session)
    long all = 0;
    for (int k = 0; k < g_serverCount; k++) {
      const Ping *q = ping_for(g_servers[k].address);
      if (q && q->state == PING_UP) all += trip ? (q->roadtrip > 0 ? q->roadtrip : 0) : q->players;
    }
    if (all == 1) _snwprintf(out, n, L"%ls", TR(L"1 SPIELER ONLINE", L"1 PLAYER ONLINE"));
    else if (all > 1) _snwprintf(out, n, TR(L"%ld SPIELER ONLINE", L"%ld PLAYERS ONLINE"), all);
    else _snwprintf(out, n, L" ");
    return;
  }
  long players = !p || p->state != PING_UP ? 0 : trip ? p->roadtrip : p->players;
  if (players == 1) _snwprintf(out, n, L"%ls", TR(L"1 SPIELER", L"1 PLAYER"));
  else if (players > 1) _snwprintf(out, n, TR(L"%ld SPIELER", L"%ld PLAYERS"), players);
  else _snwprintf(out, n, L" ");
}

static void refresh_rows(int notify) {
  for (int i = 0; i < g_rows; i++) {
    wchar_t t[400]; row_text(i, t, 400); row_value(i, t, notify);
    if (g_pageTiles && i < MAX_ROWS / 2) { count_text(i, t, 160); row_value(COUNT_ROW(i), t, notify); }
  }
}

// ---- pause page: availability, hiding it behind ours, input -------------------------------------------------------

static unsigned pad_buttons(void **selected) {
  *selected = NULL;
  unsigned char *manager = *(void **)(g_game + UI_PADS);
  if (!manager || *(void **)manager != g_game + UI_PADS_VTABLE) return 0;
  unsigned char *pad = *(void **)(manager + 0xab28);
  uintptr_t first = (uintptr_t)manager + 0x10, current = (uintptr_t)pad;
  if (current < first || current >= first + 8 * 0x1300 || (current - first) % 0x1300 || pad[4] != 1) return 0;
  *selected = pad;
  return *(unsigned short *)(pad + 0xc0);
}

static int window_focused(void) {
  DWORD id = 0; HWND w = GetForegroundWindow();
  if (w) GetWindowThreadProcessId(w, &id);
  return id == GetCurrentProcessId();
}

static int g_lastMode = -2;   // the UI mode pause_free saw last (for the log when F12 doesn't open the page)
static int pause_free(void *page) {   // free roam's pause menu, with nothing on top of it
  unsigned char *p = page;
  void *behavior = p ? *(void **)(p + 0x310) : NULL;
  g_lastMode = -2;
  if (!g_menuReady || !behavior || !*((unsigned char *)behavior + 0x78) || *(void **)(p + 0x2a0)) return 0;
  void *manager = *(void **)(g_game + UI_MODE_MANAGER);
  if (!manager) return 0;
  struct { void *object, *counter; } context = { 0 };
  ((void *(*)(void *, void *))(g_game + UI_MODE_GET))(manager, &context);
  int mode = context.object ? *(int *)((unsigned char *)context.object + 0x60) : -1;
  if (context.counter && InterlockedDecrement((volatile LONG *)((unsigned char *)context.counter + 8)) == 0) {
    ((UiAction)(*(void ***)context.counter)[0])(context.counter);
    if (InterlockedDecrement((volatile LONG *)((unsigned char *)context.counter + 12)) == 0) ((UiAction)(*(void ***)context.counter)[1])(context.counter);
  }
  g_lastMode = mode;
  return mode >= 1 && mode <= 4;   // seen 2026-12-04: 2 free roam, 3 online free roam, 4 online Road Trip, 1 free roam after it
}

// Why F12 didn't open the page (logged once per press): to find what the pause menu looks like online.
static void pause_why(void *page) {
  unsigned char *p = page;
  void *behavior = p ? *(void **)(p + 0x310) : NULL;
  logf("menu: not opened: ready %d, behavior %p (+0x78 = %d), page on top %p, UI mode %d (free roam is 2)",
       g_menuReady, behavior, behavior ? *((unsigned char *)behavior + 0x78) : -1, p ? *(void **)(p + 0x2a0) : NULL, g_lastMode);
}

static void visual_set(void *visual, unsigned key, void *value) {
  if (value && *(void **)(g_game + key)) ((void (*)(void *, void *, void *))(g_game + UI_SET_VALUE))(visual, *(void **)(g_game + key), value);
}
static void pause_restore(void) {
  if (g_hiddenPause) {
    visual_set(g_hiddenPause, UI_KEY_VISIBILITY, g_pauseVisibility);
    visual_set(g_hiddenPause, UI_KEY_OPACITY, g_pauseOpacity);
    ui_release(g_pauseVisibility); ui_release(g_pauseOpacity); ui_release(g_hiddenPause);
  }
  g_hiddenPause = g_pauseVisibility = g_pauseOpacity = NULL;
  g_pauseFade = 0;
}
static void pause_alpha(float value) {
  void *boxed = NULL;
  ((void **(*)(void **, const float *))(g_game + UI_BOX_FLOAT))(&boxed, &value);
  if (boxed) { visual_set(g_hiddenPause, UI_KEY_OPACITY, boxed); ui_release(boxed); g_pauseAlpha = value; }
}
static void pause_fade(int direction) { g_pauseFade = direction; g_pauseFadeFrom = g_pauseAlpha; g_pauseFadeAt = GetTickCount64(); }
static void pause_return(void) { if (!g_hiddenPause) return; visual_set(g_hiddenPause, UI_KEY_VISIBILITY, g_pauseVisibility); pause_fade(2); }
static void pause_tick(void) {
  if (!g_hiddenPause || !g_pauseFade) return;
  ULONGLONG elapsed = GetTickCount64() - g_pauseFadeAt;
  float progress = elapsed >= 200 ? 1.0f : (float)elapsed / 200.0f;
  float target = g_pauseFade == 1 ? 0.0f : g_pauseSavedAlpha;
  pause_alpha(g_pauseFadeFrom + (target - g_pauseFadeFrom) * progress);
  if (progress < 1.0f) return;
  if (g_pauseFade == 2) { pause_restore(); return; }
  void *boxed = NULL; int collapsed = 2;
  ((void **(*)(void **, const int *))(g_game + UI_BOX_ENUM))(&boxed, &collapsed);
  if (boxed) { visual_set(g_hiddenPause, UI_KEY_VISIBILITY, boxed); ui_release(boxed); }
  g_pauseFade = 0;
}
static void pause_hide(void *page) {
  if (g_hiddenPause) { if (g_pauseFade == 2) pause_fade(1); return; }
  void *name = NULL;
  ((void **(*)(void **, const wchar_t *))(g_game + UI_MAKE_STRING))(&name, L"LayoutRoot");
  if (!name) return;
  void *root = ((void *(*)(void **, void *))(g_game + UI_FIND_NAME))(&name, page);
  void *key = *(void **)(g_game + UI_KEY_VISIBILITY), *alpha = *(void **)(g_game + UI_KEY_OPACITY);
  if (!root || !key || !alpha) return;
  void *before = NULL, *opacity = NULL;
  ((void **(*)(void *, void **, void *))(g_game + UI_GET_VALUE))(root, &before, key);
  ((void **(*)(void *, void **, void *))(g_game + UI_GET_VALUE))(root, &opacity, alpha);
  int visible = 0; float opaque = 1.0f;
  if (!before) ((void **(*)(void **, const int *))(g_game + UI_BOX_ENUM))(&before, &visible);
  if (!opacity) ((void **(*)(void **, const float *))(g_game + UI_BOX_FLOAT))(&opacity, &opaque);
  if (before && opacity) {
    InterlockedIncrement((volatile LONG *)((unsigned char *)root + 0x10));
    g_hiddenPause = root; g_pauseVisibility = before; g_pauseOpacity = opacity;
    g_pauseSavedAlpha = *(float *)((unsigned char *)opacity + 0x28);
    g_pauseAlpha = g_pauseSavedAlpha; pause_fade(1);
  } else { ui_release(before); ui_release(opacity); }
}

// ---- opening and closing our pages ---------------------------------------------------------------------------------

static ULONGLONG g_nextAt;
static int g_closeRequested, g_cursor, g_pendingA, g_pendingX;
// Our page closes the way B closes it (the next pause-page update presses B on it).
static void close_page(int next) {
  g_next = next; g_nextAt = GetTickCount64();
  memset(g_flashUntil, 0, sizeof g_flashUntil);   // messages belong to the page they were shown on
  if (g_page) g_closeRequested = 1;
}

static void add_tile(RowSpec *rows, int *n, int kind, int server, const wchar_t *label, const wchar_t *help, const wchar_t *icon) {
  if (*n >= MAX_ROWS) return;
  RowSpec *r = &rows[*n];
  wcsncpy(r->icon, icon ? icon : L"", 95); r->icon[95] = 0;
  r->kind = kind; r->server = server; r->wide = 0;
  wcsncpy(r->label, label, 95); r->label[95] = 0;
  wcsncpy(r->help, help, 599); r->help[599] = 0;
  g_rowKind[*n] = kind; g_rowServer[*n] = server;
  (*n)++;
}
static void add_row(RowSpec *rows, int *n, int kind, int server, const wchar_t *label, const wchar_t *help) {
  add_tile(rows, n, kind, server, label, help, NULL);
}

static int open_page(void *pause, int kind) {
  RowSpec rows[MAX_ROWS]; int n = 0;
  const wchar_t *title = L"HORIZON CONNECT", *a = TR(L"Auswählen", L"Select"), *x = NULL, *y = NULL;
  wchar_t text[700];
  g_layout = LAYOUT_ROWS;
  if (kind == PAGE_LIST && intro_due()) { kind = PAGE_INTRO; g_introStep = 0; }   // the guide, once, before the list
  if (kind == PAGE_INTRO) {   // the guide: one step per page
    static const struct { const wchar_t *de, *en, *text_de, *text_en, *icon; int fresh; } steps[] = {
      { L"SO KOMMST DU HIN", L"HOW TO GET HERE",
        L"Im Pausenmenü unter Sozial: die Kacheln Freie Fahrt Online und Online-Autotour öffnen deine Server. Oder du drückst F12 (Controller: View), auch online und in der Autotour.",
        L"In the pause menu under Social: the Online Free Roam and Online Road Trip tiles open your servers. Or press F12 (controller: View), online and on a Road Trip too.",
        TILE_ICON(L"CommunityNews"), 0 },
      { L"DEINE SERVER", L"YOUR SERVERS",
        L"In der Mitte die Serverliste: wer gerade auf deinen Servern ist. A öffnet alle deine Server als kleine Kacheln (bis zu 12), in Orange wie viele Spieler da sind, darunter ihre Namen.",
        L"In the middle, the server list: who is on your servers right now. A opens all your servers as small tiles (up to 12); in orange how many players are there, their names below.",
        TILE_ICON(L"PlayerList"), 0 },
      { L"DIE TASTEN", L"THE BUTTONS",
        L"A: beitreten oder öffnen\nX: Adresse des Servers kopieren\nY: Server aus der Liste entfernen (zweimal drücken)\nB: zurück",
        L"A: join or open\nX: copy the server's address\nY: remove the server from your list (press twice)\nB: back",
        TILE_ICON(L"Extras"), 0 },
      { L"FREUNDE DAZUHOLEN", L"JOINING A FRIEND",
        L"Schickt dir jemand seine Adresse, kopiere sie einfach (Strg+C). Sie erscheint dann als eigene Kachel „neu“: A tritt bei und speichert den Server in deiner Liste.",
        L"When someone sends you their address, just copy it (Ctrl+C). It then shows up as a tile of its own marked \"new\": A joins and saves the server in your list.",
        TILE_ICON(L"NewSession"), 0 },
      { L"MEIN SERVER", L"MY SERVER",
        L"Selbst hosten: Mein Server, dann A. Dort findest du Server an/aus, Beitreten und deine Adresse. A auf Adresse kopiert sie, dann schickst du sie deinen Freunden.",
        L"Host yourself: My server, then A. There you find Server on/off, Join and your address. A on Address copies it; then send it to your friends.",
        TILE_ICON(L"PrivateOnlineSession"), 0 },
      { L"ONLINE-AUTOTOUR", L"ONLINE ROAD TRIP",
        L"Ihr stimmt ab, wohin es geht, wählt ein Auto der Klasse, fahrt zusammen hin und fahrt dort vier Events. Danach geht es zum nächsten Ziel. Der Host braucht Horizon Connect 1.4.",
        L"Vote where to go, pick a car of the class, drive there together and race four events. Then on to the next destination. The host needs Horizon Connect 1.4.",
        TILE_ICON(L"RoadTripProgress"), 1 },
      { L"LOS GEHT'S", L"LET'S GO",
        L"Diese Anleitung kommt nur einmal. A: weiter zu deinen Servern.",
        L"This guide shows only once. A: on to your servers.",
        TILE_ICON(L"JoinClub"), 0 },
    };
    const int total = (int)(sizeof steps / sizeof *steps);
    if (g_introStep < 0 || g_introStep >= total) g_introStep = 0;
    int k = g_introStep;
    g_layout = LAYOUT_GUIDE;
    title = TR(L"HORIZON CONNECT 1.4: SO GEHT'S", L"HORIZON CONNECT 1.4: HOW IT WORKS");
    a = k == total - 1 ? TR(L"Zu den Servern", L"To your servers") : TR(L"Weiter", L"Next");
    _snwprintf(g_introCount, 96, TR(L"SCHRITT %d VON %d%ls", L"STEP %d OF %d%ls"), k + 1, total, steps[k].fresh ? TR(L" · NEU", L" · NEW") : L"");
    wcsncpy(g_introNote[0], TR(steps[k].text_de, steps[k].text_en), 399); g_introNote[0][399] = 0;
    add_tile(rows, &n, ROW_INTRO, k, TR(steps[k].de, steps[k].en),
             k == total - 1 ? TR(L"A: weiter zu deinen Servern.", L"A: on to your servers.")
                            : k ? TR(L"A: weiter   B: zurück", L"A: next   B: back") : TR(L"A: weiter   B: Anleitung überspringen", L"A: next   B: skip the guide"),
             steps[k].icon);
    g_rowServer[0] = k == total - 1 ? -1 : k;   // A on the last step goes to the list
  } else if (kind == PAGE_KIND) {   // F12: which kind of online session, as the game's own tiles
    g_layout = LAYOUT_PICTURES;
    a = TR(L"Auswählen", L"Select");
    add_tile(rows, &n, ROW_KIND, 1, TR(L"FREIE FAHRT ONLINE", L"ONLINE FREE ROAM"),
             TR(L"Zusammen frei herumfahren. Der Sitzungsleiter (Stern) startet Rennen, King und Infected.",
                L"Drive around together. The session leader (star) starts races, King and Infected."),
             TILE_PICTURE(L"OnlineFreeroam"));
    add_tile(rows, &n, ROW_KIND, 2, TR(L"ONLINE-AUTOTOUR", L"ONLINE ROAD TRIP"),
             TR(L"Zusammen abstimmen, wohin es geht, hinfahren und dort vier Events fahren.",
                L"Vote together where to go, drive there and race four events."),
             TILE_PICTURE(L"OnlineRoadtrip"));
  } else if (kind == PAGE_LIST) {   // the servers, as tiles
    g_layout = LAYOUT_TILES;
    servers_load();
    g_pingAt = 0; ping_servers();
    if (!g_pickKind) g_pickKind = 1;
    title = g_pickKind == 2 ? TR(L"ONLINE-AUTOTOUR", L"ONLINE ROAD TRIP") : TR(L"FREIE FAHRT ONLINE", L"ONLINE FREE ROAM");
    a = TR(L"Beitreten", L"Join"); x = TR(L"Adresse kopieren", L"Copy address"); y = TR(L"Entfernen", L"Remove");
    if (g_newVersion[0]) {
      wchar_t label[96];
      _snwprintf(label, 96, TR(L"Update %hs", L"Update %hs"), g_newVersion);
      _snwprintf(text, 700, TR(L"Horizon Connect %hs ist erschienen (du hast " HC_VERSION_W L"). A lädt sie herunter und installiert sie, danach startet A das Spiel neu. Einstellungen und Server bleiben.",
                               L"Horizon Connect %hs is out (you have " HC_VERSION_W L"). A downloads and installs it, then A restarts the game. Settings and servers stay."), g_newVersion);
      add_tile(rows, &n, ROW_UPDATE, -1, label, text, TILE_ICON(L"Extras"));
    }
    {   // an address on the clipboard that isn't in the list yet (a friend sent it): one A joins it
      wchar_t t[128], host[256]; int port;
      clip_text(t, 128); g_clipAddress[0] = 0;
      if (t[0] && parse_address(t, host, 256, &port)) {
        _snwprintf(g_clipAddress, 128, L"%ls:%d", host, port);
        int known = g_hostAddress[0] && !_wcsicmp(g_clipAddress, g_hostAddress);
        for (int i = 0; i < g_serverCount; i++) if (!_wcsicmp(g_servers[i].address, g_clipAddress)) known = 1;
        if (known) g_clipAddress[0] = 0;
      }
      if (g_clipAddress[0]) {
        wchar_t label[96]; wcsncpy(label, host, 95); label[95] = 0; wchar_t *dot = wcschr(label, L'.'); if (dot && dot != label) *dot = 0;
        _snwprintf(text, 700, TR(L"Neuer Server aus deiner Zwischenablage: %ls\nA: beitreten – er wird dabei in deiner Liste gespeichert.",
                                 L"A new server from your clipboard: %ls\nA: join – it is saved in your list too."), g_clipAddress);
        add_tile(rows, &n, ROW_CLIP, -1, label, text, TILE_ICON(L"NewSession"));
      }
    }
    {
      wchar_t label[96]; _snwprintf(label, 96, TR(L"Mein Server", L"My server"));
      const wchar_t *help = g_agentDeleted && g_hostState <= 0
          ? TR(L"Dein playit-Agent wurde gelöscht; deine alte Adresse geht nicht mehr. A: neu einrichten (Browser, dann Alt+Tab zurück).",
               L"Your playit agent was deleted; your old address doesn't work any more. A: set up again (browser, then Alt+Tab back).")
          : !host_set_up()
          ? TR(L"Selbst hosten: A richtet es einmalig ein (playit.gg im Browser öffnet sich, anmelden, bestätigen, mit Alt+Tab zurück). Danach startet A deinen Server und du trittst bei.",
               L"Host yourself: A sets it up once (playit.gg opens in your browser: log in, confirm, Alt+Tab back). Then A starts your server and you join.")
          : TR(L"Dein Server auf diesem PC.", L"Your server on this PC.");
      (void)help;
      add_tile(rows, &n, ROW_OWN, -1, label,
               TR(L"Dein eigener Server auf diesem PC. A: öffnen (an/aus, beitreten, Adresse für deine Freunde).",
                  L"Your own server on this PC. A: open (on/off, join, address for your friends)."),
               TILE_ICON(L"PrivateOnlineSession"));
    }
    // the server list in the middle: who is on your servers; A opens all of them as small tiles
    add_tile(rows, &n, ROW_SERVERS, -1, TR(L"SERVERLISTE", L"SERVER LIST"),
             g_serverCount ? TR(L"Deine gespeicherten Server und wer gerade da ist. A: alle Server als Kacheln (A beitreten, X Adresse kopieren, Y entfernen).",
                                L"Your saved servers and who is on them right now. A: all servers as tiles (A join, X copy the address, Y remove).")
                           : TR(L"Noch keine Server gespeichert. Kopiere die Adresse eines Freundes (Strg+C), dann erscheint sie hier als Kachel „neu“.",
                                L"No servers saved yet. Copy a friend's address (Ctrl+C) and it shows up here as a \"new\" tile."),
             TILE_ICON(L"PlayerList"));
    rows[n - 1].wide = 1;
    if (g_clipAddress[0]) {   // the copied address next to the list
      RowSpec clip = rows[0]; int at = -1;
      for (int i = 0; i < n; i++) if (rows[i].kind == ROW_CLIP) at = i;
      if (at >= 0) {
        clip = rows[at];
        for (int i = at; i < n - 1; i++) { rows[i] = rows[i + 1]; g_rowKind[i] = g_rowKind[i + 1]; g_rowServer[i] = g_rowServer[i + 1]; }
        rows[n - 1] = clip; g_rowKind[n - 1] = clip.kind; g_rowServer[n - 1] = clip.server;
      }
    }
    add_tile(rows, &n, ROW_ADD, -1, TR(L"Adresse eingeben", L"Enter an address"),
             TR(L"Eine Server-Adresse von Hand eintragen. Einfacher: die Adresse deines Freundes kopieren (Strg+C) – sie erscheint dann hier von selbst als eigene Kachel.",
                L"Enter a server address by hand. Easier: copy your friend's address (Ctrl+C) – it then shows here as a tile of its own."),
             TILE_ICON(L"JoinClub"));
  } else if (kind == PAGE_SERVERS) {   // all saved servers: small tiles, 6 x 2
    g_layout = LAYOUT_GRID;
    servers_load();
    g_pingAt = 0; ping_servers();
    title = g_pickKind == 2 ? TR(L"SERVERLISTE · ONLINE-AUTOTOUR", L"SERVER LIST · ONLINE ROAD TRIP")
                            : TR(L"SERVERLISTE · FREIE FAHRT ONLINE", L"SERVER LIST · ONLINE FREE ROAM");
    a = TR(L"Beitreten", L"Join"); x = TR(L"Adresse kopieren", L"Copy address"); y = TR(L"Entfernen", L"Remove");
    for (int i = 0; i < g_serverCount; i++) {
      _snwprintf(text, 700, TR(L"%ls\nA: beitreten   X: Adresse kopieren   Y: aus der Liste entfernen (zweimal)",
                               L"%ls\nA: join   X: copy the address   Y: remove from the list (twice)"), g_servers[i].address);
      add_tile(rows, &n, ROW_SERVER, i, g_servers[i].name, text, TILE_ICON(L"PlayerList"));
    }
    if (!n)
      add_tile(rows, &n, ROW_ADD, -1, TR(L"Adresse eingeben", L"Enter an address"),
               TR(L"Noch keine Server gespeichert. Kopiere die Adresse eines Freundes (Strg+C), dann erscheint sie als Kachel „neu“, oder trage sie hier ein.",
                  L"No servers saved yet. Copy a friend's address (Ctrl+C) and it shows up as a \"new\" tile, or enter it here."),
               TILE_ICON(L"JoinClub"));
  } else if (kind == PAGE_HOST) {   // My server, as tiles
    g_layout = LAYOUT_TILES;
    title = TR(L"MEIN SERVER", L"MY SERVER");
    g_pingAt = 0; ping_servers();
    g_hostPageSetUp = host_set_up() && !g_agentDeleted;
    if (g_agentDeleted && g_hostState <= 0)
      add_tile(rows, &n, ROW_NEWAGENT, -1, TR(L"Neu einrichten", L"Set up again"),
               TR(L"Dein playit-Agent wurde auf playit.gg gelöscht; deine alte Adresse geht nicht mehr. A: neu einrichten – playit.gg öffnet sich im Browser: anmelden, bestätigen, mit Alt+Tab zurück. Du bekommst eine neue Adresse.",
                  L"Your playit agent was deleted on playit.gg; your old address no longer works. A: set up again – playit.gg opens in your browser: log in, confirm, Alt+Tab back. You get a new address."),
               TILE_ICON(L"Restart"));
    else if (!g_hostPageSetUp)
      add_tile(rows, &n, ROW_SETUP, -1, TR(L"Einrichten", L"Set up"),
               TR(L"Einmalig: A drücken. playit.gg öffnet sich im Browser (kostenlos, damit deine Freunde über das Internet zu dir kommen): anmelden oder Konto anlegen, bestätigen, mit Alt+Tab zurück. Danach siehst du hier Beitreten und deine Adresse.",
                  L"Once: press A. playit.gg opens in your browser (free, so your friends can reach you over the internet): log in or sign up, confirm, Alt+Tab back. Then Join and your address show here."),
               TILE_ICON(L"NewSession"));
    else {
      add_tile(rows, &n, ROW_HOSTTOGGLE, -1, TR(L"Server an / aus", L"Server on / off"),
               TR(L"A: deinen Server starten oder beenden. Er läuft, bis du ihn beendest oder das Spiel schließt; deine Freunde können jederzeit dazukommen.",
                  L"A: start or stop your server. It runs until you stop it or close the game; your friends can come in any time."),
               TILE_ICON(L"Quit"));
      add_tile(rows, &n, ROW_HOSTJOIN, -1, TR(L"Beitreten", L"Join"),
               g_pickKind == 2 ? TR(L"A: der Online-Autotour auf deinem Server beitreten (startet ihn, falls nötig).", L"A: join the online Road Trip on your server (starts it if needed).")
                               : TR(L"A: der freien Fahrt auf deinem Server beitreten (startet ihn, falls nötig).", L"A: join the free roam on your server (starts it if needed)."),
               TILE_ICON(L"PlayerList"));
      add_tile(rows, &n, ROW_HOSTADDR, -1, TR(L"Adresse", L"Address"),
               TR(L"A: kopieren und deinen Freunden schicken (z. B. in Discord). Wenn sie sie kopieren, erscheint dein Server bei ihnen von selbst als Kachel.",
                  L"A: copy it and send it to your friends (in Discord, say). When they copy it, your server shows up for them as a tile by itself."),
               TILE_ICON(L"CommunityNews"));
    }
  } else if (kind == PAGE_EDIT) {
    title = TR(L"ADRESSE EINGEBEN", L"ENTER AN ADDRESS");
    add_row(rows, &n, ROW_ADDRESS, -1, TR(L"Adresse", L"Address"),
            TR(L"Die Adresse vom Host, z. B. name.ply.gg:12345. Kopiere sie (Strg+C) und drücke hier A, um sie einzufügen.",
               L"The host's address, e.g. name.ply.gg:12345. Copy it (Ctrl+C) and press A here to paste it."));
    add_row(rows, &n, ROW_NAME, -1, TR(L"Name", L"Name"),
            TR(L"Wie der Server in deiner Liste heißt. Ohne eigenen Namen wird der erste Teil der Adresse genommen. A: kopierten Text als Namen übernehmen.",
               L"What the server is called in your list. Without a name the first part of the address is used. A: use the copied text as the name."));
    add_row(rows, &n, ROW_SAVE, -1, TR(L"Speichern und beitreten", L"Save and join"), TR(L"Den Server in deine Liste übernehmen und beitreten.", L"Put the server in your list and join it."));
  } else return 0;
  g_rows = n;
  g_deleteArmed = -1;
  LONG id = InterlockedIncrement(&g_pageSeq) % PAGE_POOL + 1;
  if (!write_page(id, title, rows, n, a, x, y)) return 0;
  g_pageTiles = g_layout != LAYOUT_ROWS; g_pageGrid = g_layout == LAYOUT_GRID;
  refresh_rows(0);
  void *dialog = NULL;
  ((void **(*)(void **))(g_game + UI_VIDEO_FACTORY))(&dialog);
  if (!dialog) return 0;
  if (*(void **)dialog != g_game + UI_VIDEO_VTABLE) { ui_release(dialog); return 0; }
  wchar_t uri[64]; _snwprintf(uri, 64, L"Anthem\\HorizonConnect_%ld", id);
  ((void *(*)(void *, const wchar_t *, size_t))(g_game + UI_WSTRING_ASSIGN))((unsigned char *)dialog + 0x250, uri, wcslen(uri));
  void *screens = ((void *(*)(void))(g_game + UI_SCREENS))();
  if (!screens) { ui_release(dialog); return 0; }
  g_page = dialog; g_pageKind = kind; g_pageHeld = 1; g_cursor = 0; g_pageTiles = g_layout != LAYOUT_ROWS; g_pageGrid = g_layout == LAYOUT_GRID; g_closeRequested = 0; g_pendingA = g_pendingX = 0;
  ((void (*)(void *, void *, void *))(*(void ***)screens)[0x1d8 / 8])(screens, pause, dialog);
  if (*(void **)((unsigned char *)pause + 0x2a0) == dialog) pause_hide(pause);
  else { g_page = NULL; g_pageKind = PAGE_NONE; }
  ui_release(dialog);
  logf("menu: page %d opened as %ls (%d rows)", kind, uri, n);
  if (g_page && kind == PAGE_INTRO) WritePrivateProfileStringW(L"menu", L"IntroSeen", INTRO_VERSION, g_ini);
  return g_page != NULL;
}

// ---- actions ------------------------------------------------------------------------------------------------------

static int g_joinRequested;

static void clip_text(wchar_t *out, int n) {
  wchar_t c[256];
  if (!clipboard_get(c, 256)) { out[0] = 0; return; }
  wchar_t *s = c; while (*s == L' ' || *s == L'\t' || *s == L'\r' || *s == L'\n') s++;
  int len = (int)wcslen(s); while (len && (s[len - 1] == L' ' || s[len - 1] == L'\r' || s[len - 1] == L'\n' || s[len - 1] == L'\t')) s[--len] = 0;
  for (wchar_t *p = s; *p; p++) if (*p < 0x20 || *p == 0x7F || *p == L'|') *p = L' ';   // control characters, the list's separator
  wcsncpy(out, s, n - 1); out[n - 1] = 0;
}

// The server joined or saved moves to the top of the list (the list starts on it next time).
static void server_to_front(const wchar_t *address) {
  servers_load();
  for (int i = 1; i < g_serverCount; i++)
    if (!_wcsicmp(g_servers[i].address, address)) {
      Server t = g_servers[i];
      memmove(&g_servers[1], &g_servers[0], sizeof t * (size_t)i);
      g_servers[0] = t; servers_save(); break;
    }
}

static void open_add(void) {
  g_editIndex = -1; g_editName[0] = g_editAddress[0] = 0;
  wchar_t t[128], host[256]; int port;   // an address on the clipboard is filled in
  clip_text(t, 128);
  close_page(PAGE_EDIT);
  if (t[0] && parse_address(t, host, 256, &port)) {
    _snwprintf(g_editAddress, 128, L"%ls:%d", host, port);
    say(0, TR(L"aus der Zwischenablage übernommen", L"taken from the clipboard"));
  }
}

// ---- the garage's car classes, for the host's Road Trip (it picks classes every player has a car in) ------------------

// How many cars of each class (ClassID 0 D ... 5 S2, 6 X) are in the garage: the game's own table in its database
// (Profile0_Career_Garage; the same database object guards.c reads). -1 for each: couldn't be read.
static void garage_classes(int counts[8]) {
  void *single = NULL, *db = NULL;
  for (int c = 0; c < 8; c++) counts[c] = -1;
  if (!rd(GAME_BASE + 0x354F4F8, &single, 8) || !single || !rd((BYTE *)single + 0x40, &db, 8) || !db) return;
  for (int c = 0; c < 8; c++) {
    char sql[96]; snprintf(sql, sizeof sql, "SELECT COUNT(1) AS N FROM Profile0_Career_Garage WHERE ClassID=%d", c);
    void *row = tl_query(db, sql);
    counts[c] = tl_rows(row) > 0 ? (int)tl_uint(row, "N") : -1;
    tl_release(row);
  }
}

static char g_garageMsg[256];
static wchar_t g_garageTo[256];
static DWORD WINAPI garage_thread(LPVOID unused) {
  (void)unused;
  wchar_t host[256]; int port;
  if (!parse_address(g_garageTo, host, 256, &port)) return 0;
  WSADATA wd; WSAStartup(MAKEWORD(2, 2), &wd);
  ADDRINFOW hints = { 0 }, *ai = NULL; hints.ai_family = AF_INET; hints.ai_socktype = SOCK_DGRAM;
  if (GetAddrInfoW(host, NULL, &hints, &ai) || !ai) return 0;
  struct sockaddr_in to = *(struct sockaddr_in *)ai->ai_addr; to.sin_port = htons((u_short)port); FreeAddrInfoW(ai);
  SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (s == INVALID_SOCKET) return 0;
  for (int i = 0; i < 3; i++) { sendto(s, g_garageMsg, (int)strlen(g_garageMsg), 0, (struct sockaddr *)&to, sizeof to); Sleep(300); }
  closesocket(s);
  return 0;
}

// Tells the server we are joining (NULL: this PC's own) which classes our garage has: "FH2C!{xuid: [counts]}".
static void garage_send(const wchar_t *address) {
  int c[8]; garage_classes(c);
  if (c[0] < 0) { logf("menu: the garage's classes couldn't be read"); return; }
  snprintf(g_garageMsg, sizeof g_garageMsg, "FH2C!{\"%ls\": [%d, %d, %d, %d, %d, %d, %d, %d]}", g_xuid, c[0], c[1], c[2], c[3], c[4], c[5], c[6], c[7]);
  if (address) wcsncpy(g_garageTo, address, 255); else _snwprintf(g_garageTo, 256, L"127.0.0.1:%d", g_localPort);
  g_garageTo[255] = 0;
  logf("menu: garage classes D..X %d %d %d %d %d %d %d %d, sent to %ls", c[0], c[1], c[2], c[3], c[4], c[5], c[6], c[7], g_garageTo);
  HANDLE t = CreateThread(NULL, 0, garage_thread, NULL, 0, NULL);
  if (t) CloseHandle(t);
}

static void join_address(const wchar_t *address, int roadtrip) {
  if (address && !online_set_join(address)) return;
  if (!address) online_set_join(L"");
  g_joinRequested = 1; g_joinRoadTrip = roadtrip;
  close_page(PAGE_JOIN);
}

// Join `server` (its index in the list; -1: this PC's own, which must be running) for free roam or a Road Trip.
static void join_server(int row, int server, int trip) {
  if (trip && !g_canStartRoadTrip) { say(row, TR(L"Mit dieser Spielversion nicht möglich", L"Not possible with this game version")); return; }
  if (server < 0) {
    if (g_hostState == 3) { garage_send(NULL); join_address(NULL, trip); }
    else if (g_hostState <= 0) { g_startOwn = trip ? 2 : 1; online_host(); }   // joins once it runs (page_update)
    return;
  }
  Server *s = &g_servers[server];
  const Ping *p = ping_for(s->address);
  if (trip && p && p->state == PING_UP && p->roadtrip < 0) { say(row, TR(L"Der Host braucht Horizon Connect 1.4", L"The host needs Horizon Connect 1.4")); return; }
  if (!online_set_join(s->address)) { say(row, TR(L"Adresse nicht gefunden – prüfen", L"Address not found – check it")); return; }
  wchar_t address[128]; wcscpy(address, s->address);
  server_to_front(address);
  garage_send(address);
  join_address(address, trip);
}

static int server_add(const wchar_t *address, const wchar_t *name) {
  wchar_t host[256]; int port;
  if (!parse_address(address, host, 256, &port)) return -1;
  servers_load();
  int index = -1;
  for (int i = 0; i < g_serverCount; i++) if (!_wcsicmp(g_servers[i].address, address)) index = i;
  if (index < 0) {
    if (g_serverCount == MAX_SERVERS) return -1;
    index = g_serverCount++;
    wchar_t n[64];
    if (name && name[0]) wcsncpy(n, name, 63); else { wcsncpy(n, host, 63); wchar_t *dot = wcschr(n, L'.'); if (dot && dot != n) *dot = 0; }
    n[63] = 0;
    wcscpy(g_servers[index].name, n);
    wcsncpy(g_servers[index].address, address, 127); g_servers[index].address[127] = 0;
  } else if (name && name[0]) { wcsncpy(g_servers[index].name, name, 63); g_servers[index].name[63] = 0; }
  servers_save();
  logf("menu: server saved (%ls, %ls)", g_servers[index].name, g_servers[index].address);
  server_to_front(address);
  return 0;
}

static void action_a(int row) {
  if (row < 0) return;
  int sv = g_rowServer[row];
  switch (g_rowKind[row]) {
  case ROW_SETUP: if (g_hostState <= 0) online_host(); break;
  case ROW_NEWAGENT: online_new_agent(); break;
  case ROW_HOSTMENU: close_page(PAGE_HOST); break;
  case ROW_OWN: close_page(PAGE_HOST); break;   // its own page: join, address for friends, on/off, name
  case ROW_HOSTJOIN: join_server(row, -1, g_pickKind == 2); break;
  case ROW_KIND: g_pickKind = sv; g_fromKind = 1; close_page(PAGE_LIST); break;
  case ROW_SERVERS: close_page(PAGE_SERVERS); break;   // all servers as small tiles
  case ROW_INTRO:   // the guide's next step, or after the last the server list (it is marked as seen)
    if (sv >= 0) { g_introStep = sv + 1; close_page(PAGE_INTRO); } else close_page(PAGE_LIST);
    break;
  case ROW_CLIP:
    if (!g_clipAddress[0]) break;
    if (server_add(g_clipAddress, NULL) < 0) { say(row, TR(L"Liste voll (12): erst einen Server entfernen", L"List full (12): remove a server first")); break; }
    if (g_pickKind) join_server(row, 0, g_pickKind == 2); else close_page(PAGE_LIST);
    break;
  case ROW_SERVER:
    if (g_pickKind) { join_server(row, sv, g_pickKind == 2); break; }
    g_serverPage = sv; close_page(PAGE_SERVER); break;
  case ROW_FREEROAM:
  case ROW_ROADTRIP: join_server(row, sv, g_rowKind[row] == ROW_ROADTRIP); break;
  case ROW_ADD: case ROW_EMPTY: open_add(); break;
  case ROW_UPDATE:
    if (g_updateState < 0) { ShellExecuteW(NULL, L"open", g_newUrl, NULL, NULL, SW_SHOWNORMAL); say(row, TR(L"Im Browser geöffnet (Alt+Tab)", L"Opened in your browser (Alt+Tab)")); }
    else if (g_updateState == 0) update_install();
    else if (g_updateState == 2 && game_restart()) InterlockedExchange(&g_updateState, 3);
    break;
  case ROW_NAME: { wchar_t t[64]; clip_text(t, 41); if (t[0]) wcscpy(g_editName, t); else say(row, TR(L"Zwischenablage ist leer", L"Clipboard is empty")); break; }
  case ROW_ADDRESS: {
    wchar_t t[128], host[256]; int port;
    clip_text(t, 128);
    if (t[0] && parse_address(t, host, 256, &port)) _snwprintf(g_editAddress, 128, L"%ls:%d", host, port);
    else say(row, TR(L"Keine Adresse in der Zwischenablage", L"No address on the clipboard"));
    break;
  }
  case ROW_SAVE: {
    wchar_t host[256]; int port;
    int at = -1; for (int i = 0; i < g_rows; i++) if (g_rowKind[i] == ROW_ADDRESS) at = i;
    if (!g_editAddress[0] || !parse_address(g_editAddress, host, 256, &port)) { say(at, TR(L"Erst eine Adresse einfügen", L"Paste an address first")); break; }
    if (server_add(g_editAddress, g_editName) < 0) { say(row, TR(L"Liste voll (12): erst einen Server entfernen", L"List full (12): remove a server first")); break; }
    join_server(row, 0, g_pickKind == 2);
    break;
  }
  case ROW_COPYADDR:
    if (sv >= 0 && sv < g_serverCount && clipboard_set(g_servers[sv].address)) say(row, TR(L"kopiert", L"copied"));
    break;
  case ROW_RENAME: {
    wchar_t t[64]; clip_text(t, 41);
    if (!t[0]) { say(row, TR(L"Erst einen Namen kopieren (Strg+C)", L"Copy a name first (Ctrl+C)")); break; }
    if (sv >= 0 && sv < g_serverCount) { wcscpy(g_servers[sv].name, t); servers_save(); close_page(PAGE_SERVER); }
    break;
  }
  case ROW_SRVDELETE:
    if (g_deleteArmed != sv) { g_deleteArmed = sv; break; }
    servers_load();
    if (sv >= 0 && sv < g_serverCount) {
      logf("menu: server %d deleted (%ls)", sv, g_servers[sv].address);
      memmove(&g_servers[sv], &g_servers[sv + 1], sizeof g_servers[0] * (size_t)(g_serverCount - sv - 1));
      g_serverCount--; servers_save();
    }
    close_page(PAGE_LIST);
    break;
  case ROW_HOSTTOGGLE:
    if (g_hostState == 3) { online_unhost(); say(row, TR(L"beendet", L"stopped")); }
    else if (g_hostState <= 0) { g_startOwn = 3; online_host(); }
    break;
  case ROW_HOSTADDR:
    if (g_hostAddress[0] && clipboard_set(g_hostAddress)) say(row, TR(L"kopiert – jetzt deinen Freunden schicken", L"copied – now send it to your friends"));
    break;
  case ROW_OWNNAME: { wchar_t t[64]; clip_text(t, 41); if (t[0]) { wcscpy(g_ownName, t); servers_save(); } else say(row, TR(L"Erst einen Namen kopieren (Strg+C)", L"Copy a name first (Ctrl+C)")); break; }
  }
}

// X on a tile: copy its address (for friends: My server's).
static void action_x(int row) {
  if (row < 0 || (g_pageKind != PAGE_LIST && g_pageKind != PAGE_SERVERS)) return;
  const wchar_t *address = g_rowKind[row] == ROW_SERVER && g_rowServer[row] < g_serverCount ? g_servers[g_rowServer[row]].address
                         : g_rowKind[row] == ROW_OWN ? g_hostAddress : g_rowKind[row] == ROW_CLIP ? g_clipAddress : NULL;
  if (address && address[0] && clipboard_set(address)) say(row, TR(L"Adresse kopiert – jetzt verschicken (Strg+V)", L"address copied – send it now (Ctrl+V)"));
}

// Y on a tile: remove a server from the list (twice), or stop this PC's own.
static void action_y(int row) {
  if (row < 0 || (g_pageKind != PAGE_LIST && g_pageKind != PAGE_SERVERS)) return;
  if (g_rowKind[row] == ROW_OWN) {
    if (g_hostState == 3) { online_unhost(); say(row, TR(L"Server beendet", L"server stopped")); }
    return;
  }
  if (g_rowKind[row] != ROW_SERVER) return;
  int i = g_rowServer[row];
  if (g_deleteArmed != i) { g_deleteArmed = i; return; }
  servers_load();
  if (i < g_serverCount) {
    logf("menu: server %d deleted (%ls)", i, g_servers[i].address);
    memmove(&g_servers[i], &g_servers[i + 1], sizeof g_servers[0] * (size_t)(g_serverCount - i - 1));
    g_serverCount--; servers_save();
  }
  close_page(g_pageKind);   // the same page again, without it
}

// ---- hooks --------------------------------------------------------------------------------------------------------

// The page's own button handling: on our pages A and X are ours (the game's A would accept and close the page).
typedef char (*ButtonFn)(void *, int, char);
static ButtonFn g_videoButtonNext;
// Button ids the page gets: A 18, B 45, X 67, up 24 (and 82), down 26 (and 76). The game's list moves its focus
// on up/down (we count along: the list's SelectedIndex doesn't follow the focus); A and X are ours.
// The ids are WPF's Key values (Space 18, A..Z 44.., Left 23, Up 24, Right 25, Down 26); the tiles move left/right.
enum { BTN_A = 18, BTN_B = 45, BTN_X = 67, BTN_UP = 24, BTN_DOWN = 26, BTN_LEFT = 23, BTN_RIGHT = 25 };
static char hook_video_button(void *page, int button, char pressed) {
  if (page && page == g_page && g_pageGrid &&
      (button == BTN_LEFT || button == BTN_RIGHT || button == BTN_UP || button == BTN_DOWN)) {
    // The grid (6 x 2): only moves to the tile right next to this one are passed on, so the game's focus and our
    // count can't part (at an edge, or below a tile with nothing under it, the key is kept back).
    if (!pressed) return g_videoButtonNext(page, button, pressed);   // releases always: nothing stays held
    int col = g_cursor % GRID_COLS, to = -1;
    if (button == BTN_LEFT && col > 0) to = g_cursor - 1;
    if (button == BTN_RIGHT && col < GRID_COLS - 1 && g_cursor + 1 < g_rows) to = g_cursor + 1;
    if (button == BTN_UP && g_cursor >= GRID_COLS) to = g_cursor - GRID_COLS;
    if (button == BTN_DOWN && g_cursor + GRID_COLS < g_rows) to = g_cursor + GRID_COLS;
    if (to < 0) return 1;
    g_cursor = to;
    return g_videoButtonNext(page, button, pressed);
  }
  if (page && page == g_page) {
    if (button == (g_pageTiles ? BTN_LEFT : BTN_UP) && pressed && g_cursor > 0) g_cursor--;
    if (button == (g_pageTiles ? BTN_RIGHT : BTN_DOWN) && pressed && g_cursor < g_rows - 1) g_cursor++;
    if (button == BTN_A || button == BTN_X) {
      if (pressed && !g_pageHeld) { if (button == BTN_A) g_pendingA = 1; else g_pendingX = 1; }
      return 1;   // not the game's: its A would accept and close the page
    }
  }
  return g_videoButtonNext(page, button, pressed);
}

// Y on a VideoOptions page is "reset to defaults"; on ours it is our Y (and the video settings stay as they are).
static void hook_video_reset(void *page) {
  if (page && page == g_page) { action_y(g_cursor); refresh_rows(1); return; }
  g_videoResetNext(page);
}

static void page_update(void *pause) {
  void *top = *(void **)((unsigned char *)pause + 0x2a0);
  if (!g_page) return;
  if (top != g_page) {   // closed (by B or by us)
    g_page = NULL; g_closeRequested = 0; g_pendingA = g_pendingX = 0;
    if (g_next == PAGE_NONE) g_startOwn = 0;   // left with B: no joining later on its own
    if (g_next == PAGE_NONE) {   // B: one page back (the server tiles go back to F12's first page, if they came from it)
      if (g_pageKind == PAGE_INTRO && g_introStep > 0) { g_introStep--; g_next = PAGE_INTRO; }   // the guide: a step back
      else if (g_pageKind == PAGE_EDIT || g_pageKind == PAGE_HOST || g_pageKind == PAGE_INTRO || g_pageKind == PAGE_SERVERS) g_next = PAGE_LIST;
      else if (g_pageKind == PAGE_LIST && g_fromKind) { g_next = PAGE_KIND; g_pickKind = 0; }
      else { g_pickKind = 0; g_fromKind = 0; }
      if (g_next != PAGE_NONE) g_nextAt = GetTickCount64();
    }
    g_pageKind = PAGE_NONE;
    return;
  }
  if (!g_hiddenPause) pause_hide(pause);
  if (g_pageHeld) {   // what was held when the page opened doesn't count
    void *selected = NULL; unsigned st = pad_buttons(&selected);
    if (!(st & (PAD_A | PAD_X))) g_pageHeld = 0;
  }
  if (g_pendingA) { g_pendingA = 0; logf("menu: A on row %d", g_cursor); action_a(g_cursor); }
  if (g_pendingX) { g_pendingX = 0; logf("menu: X on row %d", g_cursor); action_x(g_cursor); }
  if (g_page && g_startOwn && g_hostState == 3) {   // our server is up: join it as asked (3: only started)
    int k = g_startOwn; g_startOwn = 0;
    if (k == 1 || k == 2) { garage_send(NULL); join_address(NULL, k == 2); }
  }
  // the host page right after the first setup: show Start and the address
  if (g_page && g_pageKind == PAGE_HOST && !g_hostPageSetUp && host_set_up() && !g_agentDeleted && !g_closeRequested) close_page(PAGE_HOST);
  // the agent turned out to be deleted while the page showed Start: show "Agent deleted" / "Set up a new one"
  if (g_page && g_pageKind == PAGE_HOST && g_hostPageSetUp && g_agentDeleted && g_hostState <= 0 && !g_closeRequested) close_page(PAGE_HOST);
  if (g_startOwn && g_hostState < 0) g_startOwn = 0;
  if (g_page && (g_pageKind == PAGE_LIST || g_pageKind == PAGE_HOST || g_pageKind == PAGE_SERVER)) ping_servers();
  if (g_page) refresh_rows(1);
  if (g_page && g_closeRequested == 1 && g_videoButtonNext) {
    g_closeRequested = 2;
    g_videoButtonNext(g_page, BTN_B, 1);
    if (g_page) g_videoButtonNext(g_page, BTN_B, 0);
  }
}

static void sample_pause_input(void *page, int initial) {
  void *selected = NULL; unsigned state = pad_buttons(&selected);
  int focus = window_focused();
  int down = (state & PAD_VIEW) == PAD_VIEW || (g_menuKey && (GetAsyncKeyState(g_menuKey) & 0x8000));
  if (!initial && g_pausePage == page && selected == g_padSeen && !g_padHeld && down && focus && !g_page) {
    if (pause_free(page)) {
      logf("menu: opening HORIZON CONNECT");
      g_pickKind = 0; g_fromKind = 0;
      g_next = PAGE_KIND; g_nextAt = GetTickCount64();
    } else pause_why(page);
  }
  g_pausePage = page; g_padSeen = selected; g_padHeld = !focus || down;
}

static void hook_pause_init(void *page) {
  pause_restore();
  g_pauseInitNext(page);
  g_page = NULL; g_pageKind = PAGE_NONE;   // a pending page (g_next) still opens, if it is recent
  sample_pause_input(page, 1);
}

static void hook_pause_update(void *page) {
  g_pauseUpdateNext(page);
  page_update(page);
  if (g_next != PAGE_NONE && GetTickCount64() - g_nextAt > 8000) { logf("menu: page %d dropped (the pause menu wasn't free)", g_next); g_next = PAGE_NONE; }
  if (!g_page && g_next != PAGE_NONE && pause_free(page)) {
    int next = g_next; g_next = PAGE_NONE;
    if (next == PAGE_JOIN) {
      pause_restore();
      if (g_joinRoadTrip && g_canStartRoadTrip) {
        logf("menu: starting a private Road Trip (game traffic to %ls)", g_joinAddress[0] ? g_joinAddress : L"this PC's server");
        void *mode = *(void **)(g_game + ONLINE_MODE_OBJECT);   // as the game's own Road Trip tile does first
        if (mode) ((void (*)(void *, int, int, char))(g_game + ONLINE_MODE_SET))(mode, 1, 1, 1);
        fire_transition(page, g_game + PRIVATE_ROADTRIP_ID);
      } else if (g_canStartOnline) {
        logf("menu: starting Private Free Roam Online (game traffic to %ls)", g_joinAddress[0] ? g_joinAddress : L"this PC's server");
        fire_transition(page, g_game + PRIVATE_FREEROAM_ID);
      }
      g_joinRoadTrip = 0; g_pickKind = 0; g_fromKind = 0;
    } else if (!open_page(page, next)) pause_return();
  } else if (!g_page && g_next == PAGE_NONE && g_hiddenPause && g_pauseFade != 2) pause_return();
  pause_tick();
  sample_pause_input(page, 0);
}

// ---- the game's online tiles -----------------------------------------------------------------------------------------
// PAGE_FIRE_TRANSITION (141422F10) is what every pause tile calls: page's behavior (+0x310), if it is active (+0x78),
// gets the transition (141422F21: jmp 140335F20 with behavior + 0x60). Its start is replaced by a jump to ours, which
// does the same - except for the online sessions (free roam and Road Trip, public and private): those open our server
// list for that kind of session, and joining a server fires the private one (fire_transition, the game's own path).
static void fire_transition(void *page, void *id) {
  unsigned char *behavior = *(unsigned char **)((unsigned char *)page + 0x310);
  if (behavior && behavior[0x78]) ((void (*)(void *, void *))(g_game + FIRE_TRANSITION_NEXT))(behavior + 0x60, id);
}

static void hook_fire_transition(void *page, void *id) {
  int kind = id == g_game + PUBLIC_FREEROAM_ID || id == g_game + PRIVATE_FREEROAM_ID ? 1
           : id == g_game + PUBLIC_ROADTRIP_ID || id == g_game + PRIVATE_ROADTRIP_ID ? 2 : 0;
  if (!kind || !g_menuReady || !g_canStartOnline) { fire_transition(page, id); return; }
  logf("menu: the game's %ls tile: our server list", kind == 2 ? L"Road Trip" : L"free roam");
  g_pickKind = kind; g_fromKind = 0;
  g_next = PAGE_LIST; g_nextAt = GetTickCount64();
  if (g_page) close_page(PAGE_LIST);
}

static int hook_tiles(void) {
  static const unsigned char want[] = { 0x48,0x8b,0x89,0x10,0x03,0x00,0x00,0x80,0x79,0x78,0x00,0x74,0x09,0x48,0x83,0xc1,0x60,0xe9 };
  unsigned char *site = g_game + PAGE_FIRE_TRANSITION;
  int32_t rel; memcpy(&rel, site + 18, 4);
  if (memcmp(site, want, sizeof want) || PAGE_FIRE_TRANSITION + 22 + rel != FIRE_TRANSITION_NEXT) return 0;
  unsigned char jump[12] = { 0x48, 0xb8, 0,0,0,0,0,0,0,0, 0xff, 0xe0 };   // mov rax, hook; jmp rax
  uint64_t to = (uint64_t)(uintptr_t)hook_fire_transition; memcpy(jump + 2, &to, 8);
  DWORD old, unused;
  if (!VirtualProtect(site, sizeof jump, PAGE_EXECUTE_READWRITE, &old)) return 0;
  memcpy(site, jump, sizeof jump);
  VirtualProtect(site, sizeof jump, old, &unused);
  FlushInstructionCache(GetCurrentProcess(), site, sizeof jump);
  return 1;
}

static int swap_slot(unsigned rva, void *expected, void *with) {
  void **slot = (void **)(g_game + rva); DWORD old, unused;
  if (*slot != expected || !VirtualProtect(slot, 8, PAGE_READWRITE, &old)) return 0;
  *slot = with; VirtualProtect(slot, 8, old, &unused); return 1;
}

// Chains onto whatever is in the slots now (the game's functions, or another plugin's, e.g. EO Weather Control).
static int menu_install(const wchar_t *plugin_dir) {
  menu_key_load();
  _snwprintf(g_mediaRoot, MAX_PATH, L"%lsHorizonConnect\\Media", plugin_dir);
  _snwprintf(g_scenes, MAX_PATH, L"%ls\\UI\\Scenes\\Anthem", g_mediaRoot);
  wchar_t p[MAX_PATH];
  CreateDirectoryW(g_mediaRoot, NULL);
  _snwprintf(p, MAX_PATH, L"%ls\\UI", g_mediaRoot); CreateDirectoryW(p, NULL);
  _snwprintf(p, MAX_PATH, L"%ls\\UI\\Scenes", g_mediaRoot); CreateDirectoryW(p, NULL); CreateDirectoryW(g_scenes, NULL);
  // the pool stays from run to run, so its files are there when the game starts; missing ones are made now
  // (seen from the next start on)
  RowSpec blank = { ROW_CANCEL, -1, 0, L" ", L" " };
  for (LONG i = 1; i <= PAGE_POOL; i++) {
    _snwprintf(p, MAX_PATH, L"%ls\\HorizonConnect_%ld.xaml", g_scenes, i);
    if (GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES) write_page(i, L"HORIZON CONNECT", &blank, 1, L" ", NULL, NULL);
  }
  int32_t disp; memcpy(&disp, g_game + PRIVATE_FREEROAM_TILE + 3, 4);
  g_canStartOnline = !memcmp(g_game + PAGE_FIRE_TRANSITION, "\x48\x8b\x89\x10\x03\x00\x00\x80\x79\x78\x00\x74\x09\x48\x83\xc1\x60", 17) &&
                     !memcmp(g_game + PRIVATE_FREEROAM_TILE, "\x48\x8d\x15", 3) && PRIVATE_FREEROAM_TILE + 7 + disp == PRIVATE_FREEROAM_ID;
  if (!g_canStartOnline) logf("menu: unexpected game code; joining won't start the online free roam by itself");
  memcpy(&disp, g_game + PRIVATE_ROADTRIP_TILE + 3, 4);
  g_canStartRoadTrip = g_canStartOnline && !memcmp(g_game + PRIVATE_ROADTRIP_TILE, "\x48\x8d\x15", 3) &&
                       PRIVATE_ROADTRIP_TILE + 7 + disp == PRIVATE_ROADTRIP_ID &&
                       !memcmp(g_game + ONLINE_MODE_SET, "\x44\x89\x81\xd8\x01\x00\x00\x89\x91\xdc\x01\x00\x00\x44\x88\x89\xe0\x01\x00\x00\xc3", 21);
  if (!g_canStartRoadTrip) logf("menu: unexpected game code; Road Trips can't be started from the menu");
  if (!menu_properties()) return 0;
  g_pauseInitNext = *(UiAction *)(g_game + SLOT_PAUSE_INIT);
  g_pauseUpdateNext = *(UiAction *)(g_game + SLOT_PAUSE_UPDATE);
  g_videoResetNext = *(UiAction *)(g_game + SLOT_VIDEO_RESET);
  g_videoButtonNext = *(ButtonFn *)(g_game + SLOT_VIDEO_BUTTON);
  if (!g_pauseInitNext || !g_pauseUpdateNext || !g_videoResetNext) return 0;
  if (!swap_slot(SLOT_PAUSE_INIT, (void *)g_pauseInitNext, (void *)hook_pause_init)) return 0;
  if (!swap_slot(SLOT_PAUSE_UPDATE, (void *)g_pauseUpdateNext, (void *)hook_pause_update)) {
    swap_slot(SLOT_PAUSE_INIT, (void *)hook_pause_init, (void *)g_pauseInitNext); return 0;
  }
  if (!swap_slot(SLOT_VIDEO_RESET, (void *)g_videoResetNext, (void *)hook_video_reset)) {
    swap_slot(SLOT_PAUSE_UPDATE, (void *)hook_pause_update, (void *)g_pauseUpdateNext);
    swap_slot(SLOT_PAUSE_INIT, (void *)hook_pause_init, (void *)g_pauseInitNext); return 0;
  }
  if (!g_videoButtonNext || !swap_slot(SLOT_VIDEO_BUTTON, (void *)g_videoButtonNext, (void *)hook_video_button)) {
    g_videoButtonNext = NULL; logf("menu: the page's button handler couldn't be hooked");
  }
  g_menuReady = 1;
  if (g_canStartOnline && hook_tiles()) logf("menu: the game's online tiles open the server list");
  else logf("menu: the game's online tiles stay the game's (unexpected code)");
  logf("menu: ready (%ls / View in the pause menu)", g_menuKey ? g_menuKeyName : L"no key");
  return 1;
}

__declspec(dllexport) const wchar_t *WINAPI FH2PluginMediaDirectory(void) { return g_menuReady ? g_mediaRoot : NULL; }
