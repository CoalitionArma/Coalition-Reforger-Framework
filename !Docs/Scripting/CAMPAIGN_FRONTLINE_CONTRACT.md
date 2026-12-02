# Campaign frontline: game ↔ website contract (v1)

`CRF_CampaignComponent` puts the campaign's territory grid on a CRF TvT mission. The dedicated server
asks coalitiongroup.net which battle it is playing, moves the front while the round is live, and sends
the result back when the mission goes to the AAR. This page is the contract both sides keep to. The
website side lives in `Website_Angular/backend`; the game side in `Scripts/Game/Campaign/`.

Field names and meanings must not drift. Add fields rather than change them, and bump `v` if a
meaning has to change.

## Common

| | |
|---|---|
| Base URL | `https://api.coalitiongroup.net/api/game` |
| Auth | header `x-game-server-key`, the key in `$profile:CRF_WebsiteApiConfig.json` (same as the rally results) |
| Sides | `"BLUFOR"` and `"OPFOR"`, the Lobby's side names |
| Owner codes | `0` nobody (sea), `1` BLUFOR, `2` OPFOR |

### The territory text

Same format as Coalition Conflict's `COA_AAS_Territory`:

```
1;<originX>;<originZ>;<cell>;<width>;<height>;<owner>:<count>,<owner>:<count>,...
```

Cells run row by row from the south-west corner: x east, z north. `cell` is the square size in metres.
Chernarus is `1;0;0;100;154;154;...`.

`sectorRuns` uses the same cell order and the same `<value>:<count>,` runs, without the header. The
value is the campaign's sector index, `-1` for the sea.

## GET /campaign/battle

Sent about a second after the mission starts, with `?mission=<mission name>` (URL-encoded) so the
website can tell which mission is asking. The website may ignore it.

No battle for this server:

```json
{ "active": false }
```

A battle:

```json
{
  "active": true,
  "campaign": "harvest-red",
  "battle": 3,
  "sectorId": "mogilevka",
  "sectorIndex": 7,
  "sectorName": "Mogilevka",
  "playSectors": [7, 2, 3],
  "attacker": "BLUFOR",
  "fromSea": false,
  "mode": "Objective Chain",
  "ticketsBlufor": 40,
  "ticketsOpfor": 60,
  "forceBlufor": "2 APC, 1 mortar section",
  "forceOpfor": "...",
  "territory": "1;0;0;100;154;154;2:300,0:5,...",
  "sectorRuns": "-1:12,0:3,..."
}
```

What the game does with it:

| Field | Use |
|---|---|
| `territory` | Seeds the grid. Required: without a readable one the battle is treated as missing. |
| `sectorRuns`, `playSectors` | Only squares whose sector is in `playSectors` can change hands. Without `sectorRuns`, every held square can. |
| `sectorIndex` | The sector the battle is over: echoed in the result, and its square shares are reported. |
| `ticketsBlufor`, `ticketsOpfor` | Replace the mission's respawn tickets (team respawn mode, and only with *Apply tickets* on). Leave out or send `-1` to keep the mission's own. |
| `fromSea` | `true` switches the behind-enemy-lines pings off for the round. |
| `campaign`, `battle` | Echoed in the result. |
| `sectorName`, `attacker` | Shown in the pause menu's mission info. |
| `sectorId`, `mode`, `forceBlufor`, `forceOpfor` | Written to the server log for the GM. Not enforced. |

Failure handling: no key, an unreadable answer or a 4xx gives up at once; no answer or a 5xx is tried
three times (5 s, then 15 s apart). After that, or on `"active": false`, the component's *fallback*
attribute decides the grid (whole terrain to one side, or no territory) and **no result is uploaded**.

## POST /campaign/result

Sent once, three seconds after the mission enters the AAR state (or at game mode end if it never
does). Only sent for a battle the website handed out.

```json
{
  "v": 1,
  "sessionId": "5C1E0B7F2A9D4E10_1798848000_3fa9",
  "campaign": "harvest-red",
  "battle": 3,
  "sectorIndex": 7,
  "winner": "BLUFOR",
  "endReason": "automatic",
  "territory": "1;0;0;100;154;154;...",
  "ticketsUsedBlufor": 12,
  "ticketsUsedOpfor": 30,
  "playersBlufor": 38,
  "playersOpfor": 41,
  "deathsBlufor": 44,
  "deathsOpfor": 63,
  "sectorShareBlufor": 0.412,
  "sectorShareOpfor": 0.588,
  "startedAt": 1798848000,
  "endedAt": 1798853400,
  "mission": "COA TVT98 Ridge Line"
}
```

| Field | Meaning |
|---|---|
| `sessionId` | `<scenario GUID>_<startedAt>_<4 hex>`, unique per round. A repeat POST of the same id replaces the report. |
| `winner` | What `CRF_LoggingManager` holds: `"BLUFOR"`, `"OPFOR"`, `"DRAW"`, or `""` when the mission ended without a result. (`"INDFOR"`/`"CIV"` are possible if an admin picks them.) |
| `endReason` | The logging manager's method: `automatic`, `manual`, `timeout`, or the admin's result line. |
| `territory` | The whole grid as the round ended. Squares outside `playSectors` are unchanged by the game, and the website does not trust them anyway. |
| `ticketsUsedBlufor`, `ticketsUsedOpfor` | Tickets at round live minus tickets left. **Left out** when tickets are unlimited or the mission uses per-slot respawns. |
| `playersBlufor`, `playersOpfor` | Players slotted on each side when the round went live. |
| `deathsBlufor`, `deathsOpfor` | Player deaths per side while the round was live. Always sent. |
| `sectorShareBlufor`, `sectorShareOpfor` | Share (0-1) of the battle sector's squares each side holds at the end. Left out without `sectorRuns`. |
| `startedAt`, `endedAt` | Unix seconds: round live, and the moment the report was built. |

Answers: `200 { "success": true }`. A 4xx is not retried; no answer or a 5xx is retried up to four
times (5 s, 15 s, 45 s apart). The same JSON is always written first to
`$profile:campaign/<sessionId>.json` on the game server, so a lost upload can be entered by hand.

The GM confirms the report on the website before it is applied to the campaign.

## Putting it on a mission

1. Open the mission's game mode entity and add the component **CRF_CampaignComponent** (category
   *Game Mode Component*) beside the mode's own component. The game mode entity already has the
   `RplComponent` it needs.
2. Set *BLUFOR key* and *OPFOR key* if the mission's faction keys differ from `BLUFOR`/`OPFOR`.
3. Choose the *fallback* for when the website has no battle: whole terrain to OPFOR (default), to
   BLUFOR, or off.
4. The mission's own game mode still decides the winner. The component only tracks ground.

Other modes can read the grid through `CRF_CampaignComponent.GetInstance()`:
`GetOwnerAt(position)` / `GetOwnerKeyAt(position)` anywhere, and on the server
`GetSectorShare(sectorIndex, side)` with `GetBattleSectorIndex()`.
