# ow-link: open `ow://` links in your running game (Windows)

A small handler for address links (`ow://<world id>/<type>/<id>`) on Windows. When something on the machine opens
such a link, Windows runs this forwarder. It offers the link to each port in its config in turn, on the loopback
interface, where a `UOWLinkListener` in your running game may be listening. The first that answers `ok` has it. When
none does, it starts your game with the link as an argument, `-OWLink=<link>`.

Nothing here runs or is registered until you run the installer yourself. The game never loads these files: they are
for you, on your own machine, and for any player you hand them to.

| File | What it is |
|---|---|
| `ow-link.ps1` | The forwarder. It runs on Windows PowerShell, which every Windows has, so there is nothing to install. |
| `install.ps1` | Registers the forwarder for the current Windows user, or removes it (`-Uninstall`). |
| `ow-link.example.json` | A config to copy and edit. |

`ow-link.ps1` and `install.ps1` are the same bytes as the Unity SDK's `Tools~/ow-link` and the Godot SDK's
`addons/onlyworlds/ow-link`. The protocol, the config and the installer are shared, so one install can serve a Unity,
a Godot and an Unreal game side by side. The example config is the one file that differs: see `args` below.

## The config

```json
{
  "ports": [47615, 47616],
  "timeout_ms": 600,
  "player": {
    "path": "%LOCALAPPDATA%\\Programs\\MyGame\\MyGame.exe",
    "args": ["-OWLink={link}"]
  }
}
```

- `ports`: the ports to try, in order. Use the port your own code passes to `MakeLinkListener`. A game run in the
  editor and a packaged game can listen on two different ports. List both, in the order you want them tried.
- `timeout_ms`: how long each port may take to answer (default 600).
- `player` (optional): the program to start when no port takes the link. `path` may hold environment variables. Each
  entry of `args` is one argument, with `{link}` replaced by the link. Without a player, a link nobody takes is
  dropped.
  - **For an Unreal game, pass the link as one argument, `-OWLink={link}`**, and read it with
    `UOWLinkListener::ReadCommandLineLink`. The Unity example's `["--ow-link", "{link}"]` does not suit Unreal: a
    Development build opens a command-line word that does not start with `-` as a map, so it would try to load the
    link as one. A Shipping build ignores such a word.
- `scheme` (optional, default `ow`): the link scheme this install answers. `ow:` is the standard's own scheme, so a
  link in it means whichever OnlyWorlds app the machine has. A game that wants links of its own gives its own name
  (`"scheme": "mygame"`) and installs with `-Scheme mygame` to match. A `mygame://<world>/...` link then reaches your
  listener, and your game's command line, as the `ow://<world>/...` address it carries.

The installed config is at `%LOCALAPPDATA%\OnlyWorlds\<scheme>-link\ow-link.json` (`ow-link` for the default). You can
edit it there at any time: the forwarder reads it fresh on every link.

## Install and uninstall

From this folder:

```
powershell -ExecutionPolicy Bypass -File install.ps1 -Config my-ow-link.json
powershell -ExecutionPolicy Bypass -File "%LOCALAPPDATA%\OnlyWorlds\ow-link\install.ps1" -Uninstall
powershell -ExecutionPolicy Bypass -File install.ps1 -Scheme mygame -Config my-game-link.json
powershell -ExecutionPolicy Bypass -File "%LOCALAPPDATA%\OnlyWorlds\mygame-link\install.ps1" -Scheme mygame -Uninstall
```

The installer copies the forwarder, itself and your config to `%LOCALAPPDATA%\OnlyWorlds\<scheme>-link`, so the
handler keeps working if the plugin is updated or removed. It also writes `HKCU\Software\Classes\<scheme>`, with `URL
Protocol` and a `shell\open\command` that runs the forwarder in a hidden window. It never writes `HKLM` and never asks
for administrator rights. If an `ow:` handler that is not its own is already registered, it leaves it alone unless you
pass `-Force`. `-DryRun` prints what it would do and changes nothing. Uninstall removes the key (only when it is this
forwarder's) and the folder.

## What it will and won't pass on

- It passes only links in the install's scheme, at most 4096 characters long, made of the characters an address can
  hold. A link with a quote, a space or a backslash is refused before anything is sent or started, so it can never
  reach a command line.
- The config is never read from an argument, so an argument smuggled in beside the link cannot pick another config or
  another program to start.
- If a listener reads the link and refuses it (`refused unknown_type`, say), the forwarder stops there: no other
  listener and no player would read it either. A listener with nobody to take the link (`refused no_receiver`) and a
  port where nothing answers both pass the link on to the next.

The window is hidden, so the outcome of the last link is written to `last-run.txt` beside the config. Exit codes: 0
delivered, 1 the player started, 2 the link was refused, 3 nowhere to deliver it, 4 the config is unusable.

## The protocol

To write a listener or a sender of your own: connect to `<port>` on the loopback interface (127.0.0.1), write the link
as UTF-8 followed by `\n` (at most 4096 bytes before it), and read one line back: `ok`, or `refused <reason>`. The
listener closes the connection after answering. In Unreal, `UOWLinkListener::SendLink` is the C++ sender, and the
plain C++ core holds the protocol itself (`OWLink.h`).

As in Unity, a line also ends where its sender closes its side: a sender that writes the link and closes without a
`\n` is still answered, and the link is handed on. (Godot's listener needs the `\n`.)
