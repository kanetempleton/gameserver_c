# c_server
game server written in C


to run:

open terminal/command prompt

1. cd to this directory (ex: "cd user/desktop/server")
2. type "./compile.sh" (or copy and paste the entire file into the terminal window)
3. type "./main" to run the server

* server must be online before the client can run, so run this program first!
* note that if using a windows computer, you may need to change all forward slashes '/' to back slashes '\' in compile.sh


## Running it on a server (2026 update)

The server now plays nicely on a small Linux box behind a website:

- It listens on `127.0.0.1:10000` by default, so it's not reachable from the
  internet directly. Browsers connect through the website's WebSocket relay.
  Override with `GAME_BIND` / `GAME_PORT`.
- Passwords in `data/login/<name>.txt` are stored as PBKDF2-SHA256 hashes.
  Old plaintext accounts are upgraded automatically the next time they log in.
- `GAME_ADMINS=kane` (comma separated) lists who may use the in-game map
  editor. Nobody can by default.
- Every message ends with a `\0`, in both directions.
- The network, game and console loops sleep instead of spinning a CPU core.

Build and run:

```
cd server
./compile.sh
./main
```

As a service: see `deploy/gameserver.service`.
