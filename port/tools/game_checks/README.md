# Game checks

Scripts that run a built game by script and check what it does: pages it prints, pictures it
draws. Each game has its own folder. They need the player's disc, so CI does not run them.

| Script | What it checks |
| --- | --- |
| `hidden_run.py` | Any game: no check of its own; plays one hidden, muted run of under a minute with scripted presses and puts its pictures on one sheet. Checks may call its `run()`. |
| `pace.py` | Any game: the same presses in real time at the original, 60 and unlimited frame rates; fails unless the ticks a second and the hero's path are the same, and tables the frame times. |
| `rac3/menus.py` | Up Your Arsenal: walks every front-end page and checks each one prints, responds and keeps running. |
| `rac3/online.py` | Up Your Arsenal: hosts and joins a game through the online menus with two clients and a server on this computer, and fails unless both players are in the match. Also runs one client by script. |
| `rac3/widgets.py` | Up Your Arsenal: no check of its own; lists the widgets of a match's HUD from a memory dump. |
| `rac3/flashes.py` | Up Your Arsenal (NTSC-U): fires the Nitro Launcher and fails on a flat picture or a flash that does not brighten the frame. |
| `rac4/menus.py` | Deadlocked: walks the title, a new game, saving and loading, the pause menu and every page of its options at 4:3, 16:9 and 21:9, and checks each page prints, responds and is the same at every aspect. |

Run a script with `--help` for its arguments. A new check for any game goes in `<game>/` here,
with a row in this table.

Shared harnesses stay in their own folders: `port/tools/regress` (level tours for every game),
`port/tools/perf`, `port/tools/interface_runs`.
