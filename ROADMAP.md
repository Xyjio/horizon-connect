# Roadmap – work in progress

What Horizon Connect can do, what is being worked on, and what comes next.

Found a bug or have a wish? Open an [issue](../../issues).

**Legend:** 🚧 in progress · 📋 planned · 💡 idea (maybe) · ✅ done

## 🚧 In progress
- **Other events** - not only races but also Co-op bucket list (Infected and King are done since 1.2.0).
## 📋 Planned
- **Storm Island** – join the online free roam on Storm Island, not only on the mainland.
- **Liveries** – see the other players' liveries
- **Drivatars in online races** – the single-player Drivatars as AI opponents in online races.
- **Traffic colours** – the same colour for a traffic car on every player's screen.
- **Time of day after rejoining** – the same time for everyone after a player leaves and joins again.

## 💡 Ideas

- Player list for the host in the HORIZON CONNECT menu (who is connected).

## ✅ Done

### 1.4.2
- Works with **Extra Options 0.6.1** (mods in `mods\Forza Horizon 2\`).
- Road Trip fixes: joining on a bad connection, lap counts, no track twice per destination, joining during an event.
- Crash reports with the call stack; the player id is set even when another plugin changed it.
- A server that doesn't answer isn't joined at once; captures only when turned on.

### 1.4.1
- The server list: all saved servers as small tiles (at most 12), the players online in the middle of the page.
- Crash reports: after a crash, one click sends the log to the developer.

### 1.4.0
- **Online Road Trips**: vote, drive there together, four events per destination; classes everyone has cars in.
- New menu as tiles; the game's own online tiles open your servers; My server has its own page.
- Fix for a crash with car pack cars whose tyres the game has no data for.

### 1.3.0
- **Traffic in online free roam**, the same for everyone (hit a car and it reacts for everyone).
- The other players' cars no longer stand inside yours on the results and rewards screens.

### 1.2.3
- Fix for a player missing from the race positions of those who joined a long-running session.

### 1.2.2
- Fix for a player staying on the loading screen after picking a car for a race (taken out of the event after a
  while, the others race on; slow PCs get more time to load the track).

### 1.2.1
- Fix for the game stopping with "ApplicationClipCapture" (the game's video clips are turned off).

### 1.2.0
- **King and Infected** online.
- Crash guards from FH2MP (players coming and going, modded cars with broken data, missing data).
- Fix: a leader who left and came back could start an event the others didn't get.

### 1.1.2
- Fix for the crash at every join with a car wearing a design with vinyls.

### 1.1.1
- Fixes for races: players who join later, a new leader, joining during the countdown, ending when racers leave.
- The leader hint no longer stays on screen; gamertags arrive over bad connections.

### 1.1.0
- **Online events and races**: the leader starts an event, the others join; starting grid, shared start,
  positions, lap times and results, rewards, back to free roam. Several races in a row; players who leave drop out.

### 1.0.6
- Gamertags of the other players.
- More stable sessions (lost packets sent again, long sessions, bad packets).

### 1.0.5
- Fix for players being disconnected again and again.

### 1.0.4
- Update and restart from the server list with one button.
- The host page notices a deleted playit agent and sets up a new one.

### 1.0.3
- Same weather and time of day for everyone.
- The relay passes on all of the game's messages for other players (e.g. glass, parts coming off).
- A message in the server list when a new version is out.

### 1.0.2
- One session leader (star icon): the host, or whoever has been in the session longest; passed on when they leave.
- Collisions and repairs between players.

### 1.0.1
- In-game server list in the pause menu: add, edit, delete, status and player count of each server.
- Hosting over the internet with the built-in playit.gg agent (set up once, then start with one button).
- Joining starts the game's own *Private Free Roam Online*.
- Every player gets their own player id automatically; the save so far is copied for it.
- German and English menu texts.

See also the [changelog](CHANGELOG.md).
