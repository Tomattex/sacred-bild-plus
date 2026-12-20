# Multiplayer

LAN games over VPNs, a faster game connection over UDP, and a matchmaker that turns the LAN list into a global
lobby. The `[Net]` settings are in [`SacredBild.ini`](Configuration.md).

## What SacredBild changes

- **LAN games over VPNs**: Sacred finds LAN games through broadcasts that Windows sends on one network adapter only
  and that many VPNs don't carry, and the announced address is one Sacred picked from the first three adapters it
  found. When Sacred starts the gameserver for a hosted game, SacredBild goes along: every announcement goes out on
  every adapter with that adapter's own address, and to players who list the host in `[Net] Hosts`.
- **Game connection over UDP** (`[Net] Udp`, optional): Sacred's game connection is TCP, which waits at least 300 ms
  (doubling on every further loss) before it resends a lost packet, and after a loss holds everything behind it
  back; distant and wireless connections show that as stalls and rubber banding. With SacredBild on both sides, the
  connection runs over UDP instead (the same byte stream, kept in order by [KCP](https://github.com/skywind3000/kcp)):
  a lost packet is resent after about one round trip, the connection picks up within a round trip after an outage,
  and it survives the player's address changing (Wi-Fi to mobile, a new address from the provider). Joining a host
  without it connects over TCP as before. Every game connection logs its round trip and resends when it closes.
- **Matchmaker** (`[Net] Matchmaker`, `matchmaker/`): a small server (Go; Linux, Windows, macOS) that lists the
  games of everyone using it in Sacred's own LAN list, so that LAN mode becomes a global lobby. Joining a game gets
  the player introduced to the host, and both open their way to each other (UDP hole punching), so hosts don't need
  port forwarding with the UDP connection. Over IPv6 as well as IPv4, so hosts without a public IPv4 address (CGNAT,
  DS-Lite) can host too. Its web page shows the games (name, players), never addresses, and it logs no addresses
  unless told to.

## LAN games over a VPN

Everyone installs SacredBild. The host creates the LAN game as usual; Windows Firewall has to let `gameserver.exe`
receive on the VPN adapter (the prompt on first start, or a rule for its TCP port and UDP 2105; VPN adapters are
often in the "Public" profile).

- VPNs that carry broadcasts (ZeroTier, Hamachi, Radmin VPN, OpenVPN TAP): the game shows up in the LAN list.
- VPNs without broadcasts (WireGuard, Tailscale, OpenVPN TUN): joining players add the host's VPN address, e.g.
  `Hosts=10.8.0.2` or a Tailscale name. A shared list of all players works, a PC skips its own addresses.

The host's relay logs to `SacredBild-server.log`, the LAN list to `SacredBild.log` (lines starting with `LAN`).

## Lobby server (Closed and Open Internet)

Several lobby servers are run by players today. The multiplayer menu (Local Network / Closed Internet / Open
Internet) shows the one in use under its entries: `<` and `>` switch to the previous and next one, a click on its
name opens the list, where a click picks one, `x` removes one and the last row adds one (type `host` or `host:port`,
the port is 7066 if left out; Ctrl+V pastes, Enter or a click adds it, Esc gives up). The choice applies the next
time Closed or Open Internet is opened; LAN is not touched.

The list is `SacredBild-lobbies.txt` next to `SacredBild.ini` (one server a line, `*` before the one in use). The
first time it is filled from `Settings.cfg` (`NETWORK_LOBBY`, `NETWORK_LOBBYPORT`) and from a `servers.json` in the
game folder (another launcher's list). When an Internet screen opens, the chosen server takes the place of
`NETWORK_LOBBY` / `NETWORK_LOBBYPORT` for it, and the game writes it into `Settings.cfg` itself. A server set in
`Settings.cfg` from outside (another launcher) is taken over as the choice. With Sacred Gear, a realm chosen there
(`gear.realm`) wins over this choice.

The community lobby servers run [kryotek777/Sacred-Gold-LobbyServer](https://github.com/kryotek777/Sacred-Gold-LobbyServer).
With it:

- It refuses a banned player, and drops a request it fails on, without an answer: the game says "Connecting..." for
  good. After 20 s without a word from the lobby a note under the box says so; Cancel goes back.
- Creating a game writes the lobby and its port into `Gameserver.cfg`, but the game port stays the file's own
  `NETWORK_PORT_TCP`. If that is the lobby's port (7066), nobody can join the game: the menu says so in red under the
  lobby. `0.0.0.0` is not taken as a lobby.
- Its guide asks for the MODEM/ISDN data flow (`NETWORK_SPEEDSETTINGS : 1`), because joining with LAN failed over the
  internet. With SacredBild the LAN data flow joins as well (see `[Net] NoDelay`), and it keeps the ambient NPCs
  that MODEM/ISDN players don't see.
- The game itself already filters the game list by channel, marks games of another version with a red `!` (Join stays
  off), can't join the `## ... ##` separators, whispers with `/w name text`, leaves a channel before entering
  another, and joins a host behind the same router at its LAN address.

## Online games (matchmaker)

Everyone sets `[Net] Matchmaker` to the same server and `Udp=1` (the settings window: Network page). The host creates
a LAN game as usual; it shows up in everyone's LAN list, with the host's public address. Joining it:

1. the player asks the matchmaker to introduce it to the host; both send each other a few UDP packets, which opens
   their routers (most home routers; two players behind the strictest kind, e.g. some mobile networks on both
   sides, still need port forwarding);
2. the game connection runs over UDP to the host's `[Net] Port`: over the family `[Net] Prefer` names (IPv6 by
   default) first, and over the other one as well if that has no answer within a second (whichever answers first
   then); if neither answers within 3 s (4 s with both), the player connects over TCP to the game's port, which
   then needs to be forwarded on the host.

IPv6 needs no address translation, so step 1 almost always works there, and it reaches hosts that have no public
IPv4 address of their own (mobile networks' CGNAT, DS-Lite cable and fibre connections). Both sides need IPv6 for
that, and the matchmaker an IPv6 address (an AAAA record). Sacred itself only knows IPv4: a game the matchmaker
reaches over IPv6 only is listed with a stand-in address from 198.18.0.0/15 (Sacred has 4 bytes for a game's
address, and its LAN list tells games apart by address and name; the address is not shown in game). Such a game can
only be joined over UDP: if that fails, joining fails right away. `SacredBild.log` names the game behind each
stand-in.

In the LAN list, matchmaker games on the UDP connection whose host IPv6 reaches show that in front of their name:
`[IPv4+6]`, or `[IPv6]` (only over IPv6). All other games keep their name.

Players behind the same router as the host see the game twice; the LAN one is the one to join. The host's
gameserver logs the matchmaker and its players to `SacredBild-server.log`, a player's joins go to `SacredBild.log`
(lines starting with `Matchmaker` and `UDP`).

Running a matchmaker: see [`matchmaker/README.md`](../matchmaker/README.md) (one executable, UDP 2107 and a web page
on 8080). The protocol is described in [`UDP_PROTOCOL.md`](UDP_PROTOCOL.md).
