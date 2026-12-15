# The Horizon Connect menu – what does what

Everything Horizon Connect adds sits in the game's pause menu. This page goes through every page and every tile.
For installing see [INSTALL.md](INSTALL.md).

- [Getting there](#getting-there)
- [Buttons](#buttons)
- [The guide (first start after an update)](#the-guide)
- [HORIZON CONNECT (F12)](#horizon-connect-f12)
- [Your servers](#your-servers)
- [The server list](#the-server-list)
- [My server](#my-server)
- [Enter an address](#enter-an-address)
- [Online free roam](#online-free-roam)
- [Online Road Trip](#online-road-trip)
- [What the status lines mean](#what-the-status-lines-mean)
- [Crash reports](#crash-reports)
- [Settings](#settings)

## Getting there

| Where | What opens |
|---|---|
| Pause menu → **Social** → **Online Free Roam** (the game's own tile) | your servers, for free roam |
| Pause menu → **Social** → **Online Road Trip** (the game's own tile) | your servers, for the Road Trip |
| Pause menu → **F12** (controller: **View**) | HORIZON CONNECT: pick free roam or Road Trip first |

F12 works in the pause menu of free roam: solo, online, and on a Road Trip. It doesn't work in races, the Autoshow
and the like. Another key: [Settings](#settings).

## Buttons

| Button | Keyboard (Azimuth Mapper) | On a tile |
|---|---|---|
| A | Space or Enter | join, open, do it |
| B | E or Backspace | back |
| X | Q | copy the server's address |
| Y | R | remove the server from your list (press twice) |
| Left / Right | arrow keys | choose a tile |
| Up / Down | arrow keys | choose a row (only on *Enter an address*) |

The text under the tiles always says what the chosen tile does.

## The guide

The first time your servers open after updating (1.4, and again 1.4.1), a short guide comes first: one step per page (how to get
here, your servers, the buttons, joining a friend, My server, the Road Trip). **A** next, **B** back; B on the first
step skips it, A on the last one goes on to your servers. It shows once.

## HORIZON CONNECT (F12)

Two picture tiles, as in the game's Social tab:

| Tile | A |
|---|---|
| **ONLINE FREE ROAM** | your servers for free roam |
| **ONLINE ROAD TRIP** | your servers for the Road Trip |

B on your servers comes back here.

## Your servers

The page's title says which kind of session you join from it (ONLINE FREE ROAM or ONLINE ROAD TRIP). The tiles, from
left to right:

| Tile | Shows | A | X | Y |
|---|---|---|---|---|
| **Update 1.x** (only when a newer version is out) | the state of the update | downloads and installs it; when it's done, A again restarts the game | – | – |
| **My server** | whether your server is set up, off or running, and who is on it | opens [My server](#my-server) | copies your address for friends | stops your server |
| **Server list** (wide, in the middle) | in orange how many players are on your saved servers | opens [the server list](#the-server-list) | – | – |
| **A new server** (only when you copied an address that isn't in your list yet) | *new* and the address | saves it in your list and joins | copies the address | – |
| **Enter an address** | – | opens [Enter an address](#enter-an-address) | – | – |

How a friend's server gets into your list: they send you their address (Discord, a message), you copy it (Ctrl+C),
open your servers - it is there as a tile of its own. A joins and saves it.

The tiles only say how things are; what A, X and Y do is in the button bar at the bottom.

## The server list

All your saved servers as small tiles, six to a row, two rows: at most 12 servers. Left / Right / Up / Down choose a
tile (at the edge nothing happens).

| On a server tile | |
|---|---|
| shows | its name; in orange how many players are there, below their names (see [status lines](#what-the-status-lines-mean)) |
| A | joins |
| X | copies its address |
| Y | removes it from your list (press twice: *Y again = remove*) |
| B | back to your servers |

The server you joined last moves to the front. With 12 servers the list is full: adding another asks you to remove
one first. With no servers yet the page has one tile, *Enter an address*.

## My server

Your own server on this PC. Your PC *is* the server: it runs while your game is open, and your friends connect
straight to it through your playit.gg address.

Before it is set up:

| Tile | A |
|---|---|
| **Set up** | once: playit.gg opens in your browser (free; it is how your friends reach you over the internet). Log in or sign up, confirm, Alt+Tab back. After a few seconds this page shows the tiles below. Your playit account must be verified. |
| **Set up again** (only when your playit agent was deleted on playit.gg) | sets up a new agent; you get a new address, send it to your friends again |

When it is set up:

| Tile | Shows | A |
|---|---|---|
| **Server on / off** | *off* or *running* | starts or stops your server |
| **Join** | who is on your server | starts your server if it is off and joins it - the free roam or the Road Trip, depending on the list you came from |
| **Address** | your address | copies it; send it to your friends. It stays the same, so they add it once |

B goes back to your servers. Your server always runs the free roam and a Road Trip side by side; each friend picks
which one to join.

## Enter an address

For an address you can't copy from somewhere. Rows (Up / Down, A):

| Row | A |
|---|---|
| **Address** | pastes the address from the clipboard (it looks like `name-something.tun.ply.gg:12345`) |
| **Name** | optional: uses the copied text as the server's name (without one, the address's first part is used) |
| **Save and join** | puts the server in your list and joins it |

When you open the page with an address on the clipboard, it is filled in already. B goes back to your servers.

## Online free roam

Joining starts the game's own *Private Free Roam Online*. If *"FREE ROAM SESSION FOUND – press X"* shows at the top,
press X within 20 seconds.

- **Session leader**: the star in the player list. The host when they are there, otherwise whoever has been in the
  session longest. Only the leader starts events: drive to an event and start it as usual; everyone else gets the
  game's prompt to join. Make someone else leader: pause menu → online player list → the player → *Make session
  leader*.
- **Races, King and Infected**: starting grid, shared start, positions, results and rewards, then back to free roam.
- **Same for everyone**: weather, time of day, traffic (hit a car and it reacts for everyone), collisions.

## Online Road Trip

Join a server from the **Online Road Trip** list (or your own: My server → Join). The trip runs on its own as
Turn 10's server ran it:

| Stage | What happens | How long |
|---|---|---|
| **Vote** | three destinations; vote for one | 60 s, or 10 s once everyone voted |
| **Car select** | pick a car of the destination's class | 30 s, or 3 s once everyone picked |
| **Drive** | drive to the destination together | by distance, 2½ to 10 min; over when everyone has arrived (the others get 30 s after the first arrives) |
| **Prepare** | the event loads | until everyone is ready, at most 2 min |
| **Event** | race (or another event) at the destination | until the finish |
| **Results** | results and rewards | until everyone is through, at most 4 min |

Each destination has **four events**; after the fourth you vote for the next destination. The car classes come from
everyone's garages: the server picks classes in which every player has a car, the same for everyone. Each event has
its own number of laps (a sprint is one lap).

Players can come and go at any time and switch between free roam and the Road Trip with the other tile. The trip
starts over with a new vote when everyone has left. The host needs Horizon Connect 1.4.

## What the status lines mean

| Text | Meaning |
|---|---|
| **2 PLAYERS** (orange) and names | who is in this session on the server right now |
| *online · nobody there yet* | the server is up, nobody is in it |
| *can't be reached* | the server is off, or the host has another Horizon Connect version |
| *checking…* | the server is being asked (every few seconds while the page is open) |
| *voting* · *car select* · *driving to event 2* · *event 2 soon* · *event 2 running* · *after event 2* | where the Road Trip on that server is |
| *no Road Trip yet* | nobody is on the trip; joining starts one |
| *host needs Horizon Connect 1.4* | the host has an older version without Road Trips |
| *Confirm in your browser (Alt+Tab)* | My server: playit.gg waits for you in the browser |
| *Agent deleted* | My server: your playit agent was deleted on playit.gg → Set up again |

## Crash reports

After a crash a window asks at the next start: *Forza Horizon 2 didn't close normally last time … Send the report?*
*Yes* sends the log of the crashed run (on the host also the end of the server log of that time), the version, the
Windows version and your Horizon Connect name to the developer; IP addresses are made unrecognisable first. Closing
the game normally (its window's X, Azimuth's overlay) never asks.

## Settings

In `plugins\HorizonConnect.ini` in the mod folder (`<Azimuth folder>\mods\Forza Horizon 2\Horizon Connect`, with
Extra Options 0.4.4 `<Azimuth folder>\mods\Horizon Connect`):

| Setting | |
|---|---|
| `[menu] Key=F12` | the menu key: F1–F24, A–Z, 0–9, Insert, Delete, Home, End, PageUp, PageDown, or None. Not F5–F9 (the Azimuth Mapper's hotkeys) |
| `[menu] IntroSeen=1.4.1` | the guide was shown; delete the line to see it again |
| `[report] Ask=0` | no question after a crash (default 1: ask) |
| `[online] Captures=1` | the server records every message in `server\captures` (for finding bugs; default 0) |
| `[xbl] Gamertag=` | a name only Horizon Connect uses (no hyphen) |
| `[servers] S1=name\|address` … | your saved servers (the menu keeps these up to date) |
