# Multiplayer

Play together: one player **hosts** a game straight from the editor, and the others **join** it. There's no server to rent and no account to make. The host's computer is the server.

## Try it: the Multiplayer Test

In the launcher, click **+ NEW PROJECT** and pick **MULTIPLAYER** ("Play together"). You get a small arena with:

- six **gems** that are shared: whoever touches one first gets the point, on every screen;
- a **scoreboard** at the top showing everyone's points;
- a **lift** that goes up and down (an [Animation](animation.md));
- the script **Multiplayer** that does it all. Read it: it is a good example to copy from.

It also works alone. Press TEST and the message tells you you're playing alone.

## Hosting

1. Open the **TEST menu**: the small arrow next to **TEST**.
2. Click **HOST GAME**.

The test starts as usual, and the top of the screen shows the game's **code**, for example `60001-05ENS`. Tell it to your friends. The Output also shows the code and the port.

The players who join get **your scene as it was when you pressed HOST GAME**. They don't need your project.

Press `Esc` to end the game. Everyone who joined goes back to their editor.

## Joining

1. Open the **TEST menu** and click **JOIN GAME**.
2. Write **YOUR NAME** (it is remembered).
3. Either:
   - pick a game under **GAMES ON YOUR NETWORK** and click **JOIN**; or
   - type the **GAME CODE** (or an address like `192.168.1.20` or `85.70.1.2:47801`) and click **JOIN**.

The engine downloads the host's world and starts playing it. When you press `Esc`, or the host ends the game, your own scene comes back untouched. Nothing from someone else's game is offered to keep.

## Over the internet

The list and the codes work right away for computers on the **same network** (the same Wi-Fi or router).

To play with someone somewhere else, the host's router has to let the game in:

1. On the router, **forward UDP port 47801** to the host's computer (the router's settings, often called *Port forwarding* or *Virtual server*). If you host more than one game on one computer, the next ones use 47802, 47803 and so on.
2. Allow SLC Engine in the Windows firewall when it asks.
3. The friend joins with the host's **public address**, for example `85.70.1.2:47801`. You can find it by searching "what is my IP" on the host's computer.

The code shown by the engine holds the address on your own network, so over the internet use the public address.

## What is shared

| | |
|---|---|
| Where every player is, where they look, crouching | Yes, 20 times a second, shown as a figure with a name above it |
| The world when you join | Yes, the host's scene from when the game started |
| Messages from scripts | Yes, see below |
| Objects moving, physics, animations | No: every player's computer runs them itself, so they can be at different moments. Use messages for what has to match, like the gems in the Multiplayer Test. |
| Sounds and imported files (models, textures) | Only if the joining player has them too: they are not sent |

Every player runs the scene's scripts on their own computer. Scripts work together by sending each other **messages**.

## Scripting: Multiplayer

```slc
print(Multiplayer.Active)       -- true in a hosted or joined game
print(Multiplayer.IsHost)       -- true for the host (and when playing alone)
print(Multiplayer.MyName)       -- your name
print(Multiplayer.Count)        -- how many play, you included

for name in Multiplayer.Players do print(name) end

-- tell everyone else something (numbers, text, true/false, lists, maps, vectors, colors)
Multiplayer:Send("score", 10)
Multiplayer:Send("door", {open = true, by = Multiplayer.MyName})

-- hear it
Multiplayer.Received:Connect(function(name, value, from)
    if name == "score" then print(from .. " has " .. value) end
end)

Multiplayer.PlayerJoined:Connect(function(name) message(name .. " joined!", 2) end)
Multiplayer.PlayerLeft:Connect(function(name) message(name .. " left", 2) end)

-- where someone is (nil if there's no such player)
local p = Multiplayer:PositionOf("Pepa")
```

| Name | Kind | Meaning |
|---|---|---|
| `Active` | yes/no | Playing a hosted or joined game |
| `IsHost` | yes/no | This computer hosts the game (also true when playing alone) |
| `Code` | text | The game's code, or nil |
| `MyName` | text | Your name in the game |
| `Players` | list | Everyone's names, you first |
| `Count` | number | How many play |
| `:Send(name, value)` | method | A message to everyone else. Messages are sent again until they arrive. |
| `:PositionOf(name)` | method | Where that player is (their feet) |
| `Received` | event | `(name, value, from)`: a message from another player |
| `PlayerJoined` | event | `(name)`: someone joined (not fired for the players already there when you joined) |
| `PlayerLeft` | event | `(name)`: someone left or lost the connection |

A message sent with `:Send` goes to everyone **else**, not back to you. Do the same thing on your own computer at once, as the Multiplayer Test does with `take(...)`.

**Late joiners**: someone who joins later gets the world as it was at the start. Let the host send them what already happened when they join:

```slc
Multiplayer.PlayerJoined:Connect(function(name)
    if Multiplayer.IsHost then
        Multiplayer:Send("state", {taken = taken, scores = scores})
    end
end)
```

## Limits

- At most **16 players** in one game.
- The game's version has to match: everyone needs the same version of SLC Engine.
- There's no anti-cheat. It's meant for playing with friends.
