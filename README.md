# Multiplayer C Game: Server

**▶ Play it in your browser: [kanetempleton.com/play](https://kanetempleton.com/play)**

This is the game server for a small 2D multiplayer game I wrote from scratch in C in 2019. It has no engine and no networking library, just sockets, `select()` and text files. In 2026 I brought it back online and turned it into a free-for-all world builder. Everything in the world is made by the people who play it: the map, the tiles it's drawn with, and the NPCs and what they say.

The client (SDL2, compiled to WebAssembly for the browser) is in [gameclient_c](https://github.com/kanetempleton/gameclient_c).

![Screenshots: talking to an NPC, the map editor, the pixel art editor and the world map](docs/screenshots.png)

![Screenshots: the character creator, chat above heads with the inventory, private messages, and the equipment tab](docs/interface.png)

## What the game does

- **Multiplayer world.** You walk around a tile map with the arrow keys or by clicking, see other players, and chat with the players in the same area.
- **Building is open to everyone.**
  - Any player can open the map editor and build on a **blank** chunk.
  - A chunk that's already built can only be changed by the player who built it and by admins.
- **Player-made tiles.** An in-game pixel art editor makes 32×32 tiles, added to a shared library that everyone can paint with.
  - Each tile has a name and settings: walkable, slowness (0–9), damage per second, and swimming.
  - Admins can edit any tile; players can edit their own.
- **Player-made NPCs.** You draw a character, set its name, level and hitpoints, place it on the map, and write its dialogue in a guided editor.
  - Dialogue can have pages, and the player picks between replies. You have to stand next to an NPC to talk to it.
  - NPCs can wander within N tiles of where they were placed, and can be allowed to cross slow tiles such as water.
- **World map.** A map of every chunk that's been built, drawn from the real map data. Click any chunk to travel there.
- **Characters.** New players design how they look (body, skin, hair, shirt, legs, colours). Everyone in the chunk sees it, and it's saved with the player.
- **Private messages** between any two players, saved on the server with unread counts, so they arrive even if you were offline.
- **Inventory and stats.** Every player starts with $25 in a 40-slot inventory, at level 1 with 10 health, 1 power and 10 Cardio.
- **Combat, items and XP.**
  - Fights with NPCs run in RuneScape-style 0.6 second ticks. You and the NPC have to be next to each other.
  - Hit chance comes from accuracy against DEF. Damage comes from Power and your weapon.
  - Killed NPCs drop their item (a raccoon drops its tail) and respawn after a set time.
  - XP levels you up, and each level lets you raise a skill of your choice: Health, Power or Cardio.
  - Items can be worn: the sword and the Raccoon Tail Hat show on your character for everyone.
- **The tutorial quest.** The Tour Guide's scripted conversation tracks your progress: it gives you a sword, sends you after the raccoon, and turns its tail into a hat.
- **Health and damage.**
  - The server checks every player's tile once a second. Damaging tiles hurt, and swimming uses up Cardio and then drowns you.
  - Health comes back slowly when you're safe. At 0 health you respawn at the start with full health.
  - Walking speed is limited on the server, and slow tiles are slower to walk off.
- **Accounts.** Players can change their password in game. Passwords are stored as salted PBKDF2-SHA256 hashes, so nobody can read them.

## How it works

```
browser (WebAssembly client)
   │  WebSocket
   ▼
kanetempleton.com (Go)  ──  /game/ws relay: origin check, per-IP limits, flood protection
   │  TCP 127.0.0.1:10000
   ▼
this server (C)  ──  data/  (plain text files)
```

- **One process, three threads:**
  - a network loop (`select()` over up to 30 clients)
  - a game loop running at 20 ticks a second
  - a console that reads commands from stdin

  Game state is protected by a single recursive lock.
- **The protocol is text.** Each message is a list of fields joined by `;+;` and ends with a `\0` byte. Client messages start with a signature and the client's id. The server ignores that id: every action applies to the player logged in on that connection.
- **The world is split into chunks** of 14×12 tiles. Each chunk is a file of base-36 tile codes (`00a` = tile 10 = grass). Chunks are cached in memory, so walking doesn't touch the disk.
- **Everything is validated** on the way in:
  - lengths and character sets
  - single-step movement into walkable tiles only
  - tile codes must exist in the library
  - map edits only for the chunk you're standing in
  - rate limits on creating, saving and travelling

### Protocol (builder messages)

| Code | Direction | Meaning |
|------|-----------|---------|
| `541` | client → server | save the chunk you're in (504 characters of tile codes) |
| `542` / `544` | client → server | create a tile / an NPC type (name, settings, 1024-character pixel art) |
| `559` / `540` | client → server | edit a tile / an NPC type (admins, or whoever made it) |
| `543` / `545` | client → server | fetch tile / NPC art (up to 9 ids per request) |
| `546` / `547` / `551` | client → server | place an NPC / remove it / change its dialogue |
| `548` | client → server | talk to an NPC (you must be next to it; `edit` fetches the dialogue for its owner or an admin) |
| `549` / `550` | client → server | fetch the world map / travel to a chunk |
| `552` | client → server | fetch the tile and NPC libraries |
| `553` | client → server | set your look (9-character code) |
| `554` | client → server | fetch the minimap (your chunk and the 8 around it) |
| `555` / `556` / `557` | client → server | check a player exists / send a private message / open a conversation |
| `558` | client → server | change password |
| `530` / `531` / `532` | server → client | NPC here / NPC gone / NPC dialogue |
| `533` / `534` | server → client | player here (with name, look and health) / player gone |
| `575` / `576` | server → client | a player was hit or healed (shown to everyone in the chunk) / you died |
| `580` / `581` | client → server | wear an inventory item / take off an equipment slot |
| `582` / `583` / `584` / `585` | client → server | attack an NPC / pick up an item / level up a skill (health, power, cardio) / pick a scripted dialogue reply |
| `577` / `578` / `579` | server → client | your equipment / an item on the ground / an item gone |
| `590` / `591` | server → client | an attack animation / an NPC was hit |
| `593` / `594` | server → client | XP and level / quest progress |
| `537` | server → client | your look, and whether you've made your character yet |
| `567`–`574` | server → client | minimap, inventory, stats, player exists, conversation list, conversation, new message, account info |
| `560`–`566` | server → client | tile catalog, tile art, chunk status (who may edit), results, NPC catalog, NPC art, world map |

The older messages (login, movement, chat, map loading) are listed in `server/net/communication/Codes.h`.

### Data

The live world lives in `server/data/`. It isn't tracked by git, so `git pull` never conflicts with what players have built. On startup, anything missing is copied from `server/seed/` (the original 2019 world).

```
data/login/<name>.txt         account (PBKDF2 hash)
data/player/<name>.txt        position, look, stats, inventory, equipment, XP, quests, account creation date
data/messages/<a>__<b>.txt    a conversation (last 200 messages)
data/messages/inbox/<name>.txt  a player's conversations and unread counts
data/map/<section>.txt        a chunk: 12 rows of 14 tile codes
data/map/<section>.meta       who built it
data/tiles/tiles.txt          tile library: id, walkable/slowness/damage/swim, creator, name
data/tiles/art/<id>.txt       32x32 pixel art for player-made tiles
data/npc/npcdata.txt          NPC types (level, hitpoints, options, wandering, max hit, DEF, respawn, drop, maker, name)
data/npc/art/<id>.txt         pixel art for player-made NPCs
data/npc/spawn.txt            NPCs placed in the world
data/npc/dialogue/<key>.txt   what each placed NPC says
```

The pixel art format is 1024 characters, one per pixel, each naming a colour in a shared 64-colour palette (`0` = transparent).

## Build and run

You need `gcc` (Linux or macOS).

```
cd server
./compile.sh
./main
```

Settings are environment variables:

| Variable | Default | |
|----------|---------|--|
| `GAME_BIND` | `127.0.0.1` | address to listen on |
| `GAME_PORT` | `10000` | port |
| `GAME_ADMINS` | *(none)* | comma-separated usernames who can edit any chunk and manage any NPC |

To try it locally, build the [client](https://github.com/kanetempleton/gameclient_c) and run it next to the server.

### Running it for real

`deploy/gameserver.service` is a sandboxed systemd unit:

- it writes only to `data/`
- it can only make local network connections
- memory and CPU are capped

```
sudo cp deploy/gameserver.service /etc/systemd/system/
sudo systemctl daemon-reload && sudo systemctl enable --now gameserver
```

To update: `git pull && (cd server && ./compile.sh) && sudo systemctl restart gameserver`.

## History

I started this in May 2019 to get good at C by building a multiplayer game with nothing but the standard library and sockets. The development blog is on [kanetempleton.com/gamedevc](https://kanetempleton.com/gamedevc).

The 2026 revival kept the original code and design, with these changes:

- **Hosting:** got it running behind a website.
- **Security:**
  - hashed passwords
  - stopped trusting client-sent player ids
  - fixed a path traversal and several buffer overflows
- **Performance:** fixed CPU spins.
- **Gameplay:** added the builder, characters, private messages, inventory and stats above.
