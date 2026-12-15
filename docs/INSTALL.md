# Installing and playing Horizon Connect

## 1. What you need

- Forza Horizon 2 (Xbox One, version 1.0.0.64) that you own, running in **Azimuth 1.0.4**
- **Extra Options 0.6.1** (or 0.4.4) installed (the mod loader for Azimuth)
- Windows 10 or 11 and an internet connection

## 2. Install

1. Back up your save first: copy `<Azimuth folder>\data\titles\1A96545B\saves` somewhere.
2. Unpack `Horizon-Connect-1.4.2.zip`.
3. Copy the folder `Horizon Connect` into the mods folder of Extra Options: `<Azimuth folder>\mods\Forza Horizon 2\`
   (Extra Options 0.6 and newer; with 0.4.4 it is `<Azimuth folder>\mods\`). `mod.json` and `plugins\` must be
   directly inside `Horizon Connect`. A copy in the old place is moved there by Extra Options 0.6 by itself. Below,
   *the mod folder* means this `Horizon Connect` folder.
4. Check your player name – the name next to the round profile icon at the top right of Azimuth's start window.
   Everyone in your group should have a different one, and it must not contain a hyphen (`-`), or the game
   shows "Player 1" instead. For a name used only by Horizon Connect, set `Gamertag=` in
   `plugins\HorizonConnect.ini` in the mod folder.
5. Start the game. If Windows Firewall asks about `python` or `playitd`, allow it.

At the first start you get your own player id automatically. Your save so far is copied for it, so you keep your
progress; the original stays as it was.

## 3. Open the menu

Both ways are in the pause menu:

- the **Social** tab → the game's own tiles **Online Free Roam** or **Online Road Trip**: your servers for that kind
  of session;
- **F12** (controller: **View**) in free roam (also online and on a Road Trip): HORIZON CONNECT opens with two tiles,
  Online Free Roam and Online Road Trip; pick one for your servers.

The first time after updating a short guide shows how the menu works: A next, B back; after the last step
you get to your servers.

| Button | |
|---|---|
| A | join, open |
| B | back |
| X | copy a server's address |
| Y | remove a server from your list (press twice) |
| Left / Right (Up / Down) | choose a tile |

In the middle of the page is the **server list**: in orange how many players are on your servers. A opens all your
saved servers as small tiles (at most 12): in orange how many players are on each, their names below (or *can't be
reached*). What every page and tile does: [MENU.md](MENU.md).

With the Azimuth Mapper's default keyboard layout: A = Space or Enter, B = E or Backspace, X = Q, Y = R,
Left/Right = arrow keys.

Don't use F5–F9 for anything with the Azimuth Mapper running: they are its hotkeys. F6 switches its mouse pointer
mode, in which W and S no longer accelerate or brake; if that happened, press F6 once outside the menu. Another key
for the menu can be set with `Key=` under `[menu]` in `HorizonConnect.ini`.

## 4. Join a friend

1. Ask the host for their address (e.g. on Discord). It looks like `name-something.tun.ply.gg:12345`.
2. Copy it (Ctrl+C).
3. In the game: pause menu → Social → **Online Free Roam** (or **Online Road Trip**). The address you copied is
   there as a tile of its own, marked *new* → A. It is saved in your list as well.
   (Or: **Enter an address** → A → **Address** → A pastes it → **Save and join**.)
4. If *"FREE ROAM SESSION FOUND – press X"* shows at the top, **press X** (within 20 s).

Next time it is in your server list: A on the server list (the tile in the middle), then A on the server joins.

## 5. Host

The first time (once):

1. Pause menu → Social → **Online Free Roam** → **My server** → A → **Set up** → A.
2. Your browser opens playit.gg (free; it is how your friends reach you over the internet). Log in or sign up and
   confirm. (**Make sure your account is verified**, or the game won't be able to set up a tunnel.)
3. Go back to the game. After a few seconds the page shows **Server on / off**, **Join** and **Address**.

Every time:

1. **My server** → A → **Join** → A (it starts your server if it isn't running), then X at *"session found"*.
2. **Address** → A copies it. Send it to your friends. It stays the same; when they copy it, your server shows up
   for them as a tile by itself.
3. When you are done: **Server on / off** → A, or just close the game.

Your server runs the free roam and a Road Trip at the same time; your friends choose which one to join.

Your game must keep running while you host: your PC *is* the server. There is no central server - your friends
connect straight to your PC through your playit.gg address, and the session ends when you close the game.

## 6. Race together

1. The session leader (star in the player list) drives to a race in free roam and starts it as usual, choosing
   the event's options.
2. Everyone else gets the game's prompt that an event is starting and can join it (about 15 seconds).
3. Everyone picks a car and waits on the starting grid; the race starts for all at the same time.
4. After the race: results, rewards, and everyone drives on in free roam. The leader can start the next one.

A race ends a few seconds after the last player crossed the line, or 30 seconds after the first one. Players who
leave the race or lose the connection drop out; the others race on. Only the host needs version 1.1.0 or newer for
this.

**Traffic** (1.3.0): free roam has traffic again, the same for everyone. The games share it out - each drives
the traffic cars near it - and a car someone hits goes over to that player's game, so it reacts for everyone. The
host needs 1.3.0; everyone should update. Races have their own traffic where the event has any.

**King and Infected** (the Playground games) start the same way. The crown or the infection passes on when cars
touch. King ends at the time limit the leader picked, Infected when everyone is infected. The host needs 1.2.0.

## 7. Road Trip

1. Pause menu → Social → **Online Road Trip** → the server → A (your own: **My server** → **Join**).
2. **Vote** where to go. Once everyone has voted, the vote closes after a few seconds.
3. **Pick a car** of the destination's class. The server picks classes in which every player has a car.
4. **Drive there** together. When everyone has arrived (or the time is up) the event starts.
5. The destination has four events; after the fourth you vote for the next destination.

Players can come and go at any time, and switch between free roam and the Road Trip with the other tile. The host
needs 1.4.0. With four players or more the trip can pick team events, which haven't been tested yet.

## 8. Troubleshooting

- **"can't be reached"** – the host hasn't started the server, or you have different Horizon Connect versions.
  When a new version is out, your servers page has an **Update** tile: A installs it, A again restarts the game.
- **No traffic, or traffic cars snap back when you hit them** – the host needs 1.3.0 for traffic; update too, so
  that hitting a traffic car works for you.
- **Traffic cars have another colour than on your friend's screen** – known in 1.3.0; each game picks the colour.
- **"Agent deleted" when hosting** – your playit agent was deleted on playit.gg: **My server** → **Set up again** → A.
  You get a new address; send it to your friends. (A free playit account has room for one agent.)
- **Can't start an event** – only the session leader (star in the player list) can, and at least one other player
  must be in the session. Make someone else the leader: pause menu → online player list → the player → *Make
  session leader*.
- **Started an event and the menu is stuck** – the host has a version before 1.1.0; restart the game, the host updates.
- **Nothing happens after A / the search never ends** – try again from the menu; if that doesn't help, restart the
  game.
- **F12 does nothing** – it works only in free roam's pause menu, also online and on a Road Trip (not in races, the
  Autoshow, …). The Social tab's Online Free Roam / Online Road Trip tiles open your servers too.
- **"host needs Horizon Connect 1.4"** on a Road Trip tile – the host has an older version; they update.
- **The browser doesn't open when hosting** – check whether a window opened behind the game (Alt+Tab).
- **"Azimuth stopped: activation Windows.Xbox.Media.Capture.ApplicationClipCapture"** – the game tried to record a
  video clip; fixed in 1.2.1, update.
- **A player stays on the loading screen after picking a car** – their game couldn't load the event (for example a
  car from a DLC or car pack they don't have, or a very slow PC). Since 1.2.2 the host's server takes them out of the
  event after a while: they are back in free roam and the others race on. The host needs 1.2.2.
- **A player is missing from the race positions (top right) of the others** – happened when players joined a
  session that had been running for a while: the host's server sent them packets bigger than the game reads, so
  part of the other players' data never arrived. Fixed in 1.2.3; the host needs it.
- **Reporting a problem** – send `plugins\HorizonConnect.log` from the mod folder (it is written anew at every start).
  A crash is better sent with the crash report (section 9).

## 9. Crash reports

If the game crashed, a window asks at the next start whether to send a crash report. *Yes* sends the log of the
crashed run (on the host also the end of the server log of that time), the version, the Windows version and your
Horizon Connect name to the developer; IP addresses are made unrecognisable first. Closing the game normally never
asks. Don't want the question: `[report] Ask=0` in `HorizonConnect.ini`.

## 10. Uninstall

Delete the mod folder (`<Azimuth folder>\mods\Forza Horizon 2\Horizon Connect`, with Extra Options 0.4.4
`<Azimuth folder>\mods\Horizon Connect`). Your original save is unchanged.
