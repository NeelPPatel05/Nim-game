# nimd

A multiplayer server for the game Nim, written in C. It pairs players as they connect and runs every match in its own thread, so many games can go on at once.

## The game

There are five piles of 1, 3, 5, 7 and 9 stones. On your turn, take as many as you want from a single pile. Whoever takes the last stone wins.

## Try it

You need Linux (or WSL on Windows), `gcc` and `make`.

```
make
./nimd 5050
```

Then open two more terminals, one for each player:

```
./nim localhost 5050 Ana
./nim localhost 5050 Ben
```

A turn looks like this:

```
  1  o
  2  o o o
  3  o o o o o
  4  o o o o o o o
  5  o o o o o o o o o
Your turn (pile, then how many): 5 9

  1  o
  2  o o o
  3  o o o o o
  4  o o o o o o o
  5
Waiting for Ben...
```

## How it works

- **Matchmaking:** the first player waits until a second one connects, then the pair goes to a new thread and the server is free for the next two.
- **Names:** a table protected by a mutex tracks everyone who is connected, so two people can't use the same name at once.
- **Moves:** the server keeps the board and checks every move. A bad one gets an error, and the same player goes again.
- **Leaving early:** if a player disconnects, the other wins by forfeit. The server notices on the missing player's turn.

## Protocol

Messages are plain text over TCP, with fields separated by `|`. Each starts with a version and the length of what follows, like `0|09|MOVE|4|3|`.

| Message | Sent by | Meaning |
|---|---|---|
| `OPEN\|name\|` | Player | Join with this name |
| `WAIT\|` | Server | You're in |
| `NAME\|number\|opponent\|` | Server | Your player number and who you're facing |
| `PLAY\|number\|board\|` | Server | Whose turn it is, and the stones left |
| `MOVE\|pile\|count\|` | Player | Take stones (piles count from 0 here) |
| `OVER\|winner\|board\|reason\|` | Server | Game over, with `Forfeit` if someone left |
| `FAIL\|code message\|` | Server | Something was wrong, like `33 Quantity` |

## Files

- `nimd.c`: the server, matchmaking and game threads
- `game_logic.c`: the board and its rules
- `protocol.c`: reading and writing messages
- `nim.c`: the terminal client

Both programs build with AddressSanitizer and UndefinedBehaviorSanitizer turned on, to catch memory bugs while playing.

This started as a course project, which defined the message format.
