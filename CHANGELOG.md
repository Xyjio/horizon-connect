# Changelog

## 1.4.2 (not released yet)

- **Extra Options 0.6.1** works (tested with Extra Options 0.6.1 on Azimuth 1.0.4: loading, menu, hosting and
  joining free roam). Extra Options 0.6 keeps its mods in `mods\Forza Horizon 2\` and moves `mods\Horizon Connect`
  there by itself; the guides now say so.
- The player id is set even when another plugin has put its own id into Azimuth (a crash report had "original bytes
  differ": the game and the server used different ids).
- A crash report now has the crash's registers and call stack. Before, other mods could use up the 20 logged
  exceptions, and the report had only the address.
- **Road Trip:** joining with a lost first packet put the player into free roam; the lap count of an event no longer
  goes back and forth thousands of times; a destination's four events are on four different tracks; whoever comes
  in during an event drives to the destination and joins the next one instead of waiting at "Fast travel" for good.
- A server that doesn't answer isn't joined at once (A again within 5 s joins all the same).
- Captures (`server\captures`) only with `[online] Captures=1`.
- The text for a deleted playit agent points to *My server*.

## 1.4.1

- **The server list.** The servers page now has a wide *Server list* tile in the middle with the number of players
  online on your servers; A opens all your saved servers as small tiles (6 × 2, like the pause menu) with the same
  buttons (A join, X copy the address, Y remove). Before, only the first few saved servers fitted on the page and
  the others couldn't be reached. At most 12 servers are kept; a 13th asks to remove one first.
- The tiles only say how things are (*running*, *off*, *new* …); what A does is in the button bar below.
- **Crash reports.** When the game crashed, a window asks at the next start whether to send a report to the
  developer. *Yes* sends the log of the crashed run (on the host also the end of the server log of that time), the
  version, the Windows version and your Horizon Connect name; IP addresses are made unrecognisable first. Closing
  the game normally never asks. `[report] Ask=0` turns the question off.
- Server logs older than a month are deleted (besides: at most 30, together at most 200 MB).
- The guide to click through shows once more after updating, for the new server list.

## 1.4.0

- **Online Road Trips** (ported from FH2MP's road trip, GPL-3.0). Every server now runs a Road Trip next to its
  free roam, on the same address: vote where to go (the vote closes early once everyone has voted), pick a car of
  the destination's class, drive there together and race its four events, then vote for the next destination.
  - The car classes come from everyone's garages: the server picks classes every player has a car in, the same
    for everyone.
  - Each event has its own number of laps (a sprint is one lap; the game wrote 3 laps into every event).
  - Players can come and go between free roam and the Road Trip; the trip starts over when everyone has left.
- **New menu, as tiles.** The game's own tiles in the pause menu (Social: Online Free Roam, Online Road Trip) now
  open your servers; F12 still works and now opens in online free roam and on a Road Trip too.
  - Every server is a tile with the number of players in orange and their names below.
  - **My server** has a page of its own: Server on/off, Join, Address (A copies it for your friends).
  - An address you copied (Ctrl+C) shows up as a new tile by itself: A joins and saves it.
  - On a server tile: A joins, X copies the address, Y removes it from the list (twice).
- A short guide to click through (A next, B back) shows how the new menu works, the first time the server list
  opens after updating (once).
- Fix: the game could stop when a player drove a car from a car pack whose tyres the game has no data for. The
  crash guard for broken engine data now also checks the drivetrain, the body, the clutch and the tyres (FH2MP).
- The host needs 1.4.0 for Road Trips; everyone should update for the new menu and the crash fix.
- Known: with four players or more a Road Trip can pick team events, which haven't been tested yet.

## 1.3.0

- **Traffic in online free roam**, the same for everyone (ported from FH2MP's traffic manager, GPL-3.0). The host's
  server shares the traffic out between the players' games, as Turn 10's server did: each game drives the traffic
  cars near it and the others see them at the same places. A traffic car someone hits goes over to that player's
  game, so it reacts for everyone instead of snapping back. Events have their own traffic.
  - A car handed to a player arrives in one packet with its state (sent apart, it could stay invisible over the
    internet); messages a game sends again until they are acked count once.
- After the finish of an online race, the other players' cars are hidden from you until they are back in free
  roam: they rolled out to the same place and stood inside your car on the results and rewards screens.
- The host needs 1.3.0 for both; every player should update so that hitting a traffic car works for them too.
- Known: traffic cars can have a different colour for each player; after a player leaves and joins again, the
  time of day can differ.

## 1.2.3

- Fix: a player could be missing from the race positions (top right) of the others, while racing normally and
  showing up again in free roam. It happened to players who joined a session that had been running for a while
  (or joined again): the host's server sent them the session so far in packets of 2-3 KB, but the game reads at
  most 1200 bytes. Those packets never arrived, and the other players' data in them stayed out of date for good.
  Packets are now at most 1200 bytes.
- Only the host needs 1.2.3.

## 1.2.2

- Fix: a player could stay on the loading screen for good after picking a car for an online race. That happened
  when their game couldn't load the event (for example another player's car from a DLC or car pack they don't
  have) or took longer than a minute to load the track - the race then started without them. Now:
  - who hasn't loaded the cars 20 s after the others have (at the latest 60 s after the countdown) is taken out of
    the event and is back in free roam; the others race on. If nobody loads, the event ends for everyone;
  - the race waits up to 4 minutes for a slow PC to load the track (it was 1 minute).
  Both as FH2MP (GPL-3.0) does it.
- The host's server log says when each player loaded the cars and the track, and who was taken out.
- Only the host needs 1.2.2.

## 1.2.1

- Fix: the game could stop out of the blue with "Azimuth stopped: activation
  Windows.Xbox.Media.Capture.ApplicationClipCapture" (naming HorizonConnect.dll). At notable moments the game
  records a video clip (the Xbox's Game DVR), which Azimuth can't do. The plugin now turns those clips off with the
  game's own switch for it. The error came from the game, not from online play - it could happen in solo free
  roam too.

## 1.2.0

- **King and Infected** (the Playground games) online. The session leader starts them like a race; the server says
  who has the crown or is infected, takes the hits the games report and tells everyone. King ends at the time
  limit the leader picked; Infected when everyone is infected (or at the time limit).
- **Crash guards** (ported from FH2MP, GPL-3.0). The game no longer stops when:
  - a player comes or goes just as the game updates the other cars;
  - a car has broken engine data (for example a modded car) - it is shown as the game's own stand-in car;
  - a car's upgrade data is missing;
  - the game logs something for a player it has no record of.
  `[guards] Enabled=0` switches them off.
- Fix: when the session leader left and came back, the next event they set up didn't reach the others (they got
  the previous event instead).
- Only the host needs 1.2.0 for King and Infected; the crash guards help everyone who has them.

## 1.1.2

- Fix: a player whose car wore a design with vinyls (layers) saved online crashed at every join ("Azimuth stopped:
  CreatePlacementTexture2D of semantics not carried"). The game draws such a design into a texture Azimuth can't
  make; the plugin now makes it as an ordinary texture instead (the fallback comes from FH2MP, GPL-3.0). The
  design may look a little wrong, the game goes on.
- The local server sends designs with layers only to a game that has this fix.

## 1.1.1

- Fix: a player who came into the session after the leader had set up an event crashed when joining the next
  event on the same route. Players who come later now get the event's whole setup.
- A player who comes into the session (or comes back) while an event is counting down gets the join prompt too.
- After the leader role was passed on, the new leader's event setup could be lost for the others; fixed.
- A race ends right away when the players still racing leave and everyone left has finished.
- The leader's hint "You are the president ..." no longer stays on screen all session (`ShowLeaderHint=1` in
  `[online]` brings it back). It also showed the new leader twice in the online player list.
- Gamertags of the others are asked for up to three times, so a lost packet no longer shows "Driver 1234".
- The host's server log names each event, its players, finish times and why it ended.

## 1.1.0

- **Online events and races.** The session leader (star) starts an event in online free roam as usual; the others
  get the game's join prompt. Everyone who joins picks a car, is on the starting grid, and the race starts at the
  same moment for all. Positions, lap times and results are shared, and afterwards everyone gets their rewards and
  drives on in free roam. Races can follow one another;
  a player who leaves or is disconnected drops out of the race, the others race on.
- Only the host needs 1.1.0 for races (the server does the work); still, everyone should update.
- Tested with a simulated internet line (150-250 ms ping, 5 % of packets lost) between two players.

## 1.0.6

- The other players' gamertags instead of "Driver 1234" (everyone in the session needs 1.0.6 for this).
- More stable sessions over the internet: lost packets are sent again, objects keep updating in long sessions,
  bad or strange packets are skipped, and unusable weather values are ignored.
- The host's server only listens to this PC and the playit tunnel (for LAN play without playit:
  `OpenToLan=1` in `[online]`), and the local web server answers only the game.
- A mod folder copied to another PC gets its own player id there; settings keep any characters (the ini is
  stored as Unicode); old server logs and captures are cleaned up.
- The update check also finds releases marked as pre-release; restarting after an update waits for open game
  windows instead of ending the game by force.
- Note: starting an event (race) in online free roam doesn't work yet and can lock the menu.

## 1.0.5

- Fix: players were disconnected again and again. When a part of a roadside object came off, the host's server
  read the message wrongly and stopped; after 15 s everyone was dropped. A bad packet no longer stops the server,
  and that message is read correctly (the part coming off isn't shown to the others yet).
- Packets from outside the game (port scans through the tunnel) no longer take player slots.

## 1.0.4

- Update with one button: when a new version is out, A on its row in the server list downloads and installs it,
  then A restarts the game. Your settings and servers stay. (From 1.0.3 you update by hand once more.)
- When your playit agent was deleted on playit.gg, the host page says "Agent deleted" and offers "Set up a new
  one".

## 1.0.3

- Same weather and time of day for everyone: the server takes the weather from the first player's game and
  sends every change to all players. The time of day starts at 10:00 when the server starts; online, a game day
  lasts 30 minutes.
- The relay now reads every message the game sends and passes on the ones for other players (also breaking
  glass and parts coming off).
- The server list shows when a new version of Horizon Connect is out (A opens the download page). Turn it off
  with `CheckUpdates=0` in `[online]`.
- Note: still no traffic in online free roam.

## 1.0.2

- One session leader (star icon in the player list, "You are the leader" hint): the host when they join,
  otherwise whoever has been in the session longest. It passes on when the leader leaves or hands it over.
  The session is now invite-only (private), as the game expects for private free roam.
- Car-to-car collisions and repairs are sent between players.
- The relay keeps every player's updates in order, even when packets arrive out of order.
- Note: the crown next to gamertags is the VIP badge (Extra Options `OfflineVIP`), not the leader.

## 1.0.1

First public version.

- In-game server list in the pause menu (F12 / View): add, edit, delete servers; status and player count of each
  server; join with one button (starts Private Free Roam Online).
- Hosting over the internet with the built-in playit.gg agent: set up once in the menu, then start, copy the
  address, stop.
- A local server on every player's PC (web services) and a relay for the host (game traffic), started and stopped
  with the game.
- Every player gets their own player id automatically; the save so far is copied for it.
- German and English menu texts.
