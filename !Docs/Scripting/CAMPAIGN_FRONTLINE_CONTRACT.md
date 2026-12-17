# Campaign frontline: game ↔ website contract (v2)

`CRF_CampaignComponent` puts the campaign's territory grid on a CRF TvT mission. The dedicated server
asks coalitiongroup.net which battle it is playing, moves the front while the round is live, and sends
the result back when the mission goes to the AAR. Since v2 the battle also carries what each side
committed, and the game briefs players on it, runs the stratagems, tracks the secondary objectives and
counts the vehicles fielded and lost. This page is the contract both sides keep to. The
website side lives in `Website_Angular/backend`; the game side in `Scripts/Game/Campaign/`.

Field names and meanings must not drift. Add fields rather than change them, and bump `v` if a
meaning has to change. v2 only added fields: a v1 website still works with a v2 game (no forces, no
secondaries), and a v1 report is still accepted by the website.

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
website can tell which mission is asking. When the GM has named the battle's mission on the website
(Game Master page, *Battle mission*), only that mission is given the battle, and only its result is
accepted. Names are compared without case. With no mission named, any mission that asks gets it.

No battle for this server (`reason` is optional and goes to the server log):

```json
{ "active": false, "reason": "The battle is set for the mission \"COA TVT98 Ridge Line\"" }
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
  "fortifyBlufor": 0,
  "fortifyOpfor": 300,
  "forceBlufor": "2 APC, 1 mortar section",
  "forceOpfor": "...",
  "territory": "1;0;0;100;154;154;2:300,0:5,...",
  "sectorRuns": "-1:12,0:3,...",

  "v": 2,
  "objective": "Take the crossroads",
  "objectiveBrief": "...",
  "secondariesBlufor": ["Cut the road north of the village", "Hold the church for ten minutes"],
  "secondariesOpfor": ["...", "..."],
  "hullsBlufor": ["apc|2|APC", "transportHelo|1|Transport helicopter"],
  "hullsOpfor": [],
  "packagesBlufor": ["mg|3|Machine gun team"],
  "packagesOpfor": [],
  "stratagemsBlufor": ["recon|Recon flyover"],
  "stratagemsOpfor": ["fire|Off-map fire mission"],
  "assignmentsBlufor": ["1st Squad|apc|1|APC"],
  "assignmentsOpfor": [],
  "rosterBlufor": ["a1b2c3d4-...|Company HQ|Company Commander|Troy|C", "|1st Squad|Rifleman|Sam|"],
  "rosterOpfor": [],
  "site": "Mogilevka|7525|5160|120",
  "spawnBlufor": "6420|5980",
  "spawnOpfor": "7710|4890"
}
```

The v2 lists are flat text so the game reads them without a schema. `|` never appears inside a part.

| List | Entry |
|---|---|
| `hulls*`, `packages*` | `<key>|<count>|<name>` |
| `stratagems*` | `<key>|<name>`. An Observation Post in the battle's sector or a neighbor adds `recon` for its side. |
| `assignments*` | `<element>|<key>|<count>|<name>`: part of the force the commander gave to one roster element |
| `secondaries*` | That side's secondary objectives as text, already resolved by attacker and defender |

Vehicle class keys: `light`, `truck`, `repairTruck`, `ammoTruck`, `fuelTruck`, `msp`, `gunTruck`, `apc`, `ifv`, `tank`, `transportHelo`, `attackHelo`. `msp` is the mobile spawn point, the command truck.
Stratagem keys: `weather`, `recon`, `forward`, `fire`, `reserve`.

What the game does with it:

| Field | Use |
|---|---|
| `territory` | Seeds the grid. Required: without a readable one the battle is treated as missing. |
| `sectorRuns`, `playSectors` | Only squares whose sector is in `playSectors` can change hands. Without `sectorRuns`, every held square can. |
| `sectorIndex` | The sector the battle is over: echoed in the result, and its square shares are reported. |
| `ticketsBlufor`, `ticketsOpfor` | Replace the mission's respawn tickets (team respawn mode, and only with *Apply tickets* on). Leave out or send `-1` to keep the mission's own. |
| `fortifyBlufor`, `fortifyOpfor` | Replace each side's budget on the mission's `CRF_FortifyManagerComponent`, in points. Only the defender can reserve any. Leave out to keep the mission's own. |
| `fromSea` | `true` switches the behind-enemy-lines pings off for the round. |
| `campaign`, `battle` | Echoed in the result. |
| `sectorName`, `attacker` | Shown in the pause menu's mission info. |
| `sectorId`, `mode`, `forceBlufor`, `forceOpfor` | Written to the server log for the GM. Not enforced. |
| `roster*` | One entry for each filled roster slot: `<arma guid>|<element>|<role>|<name>|<rank>`. The GUID is the one saved on the player's website profile and is empty when they have none. Rank is `C` for the Company Commander, `L` for other leaders, empty otherwise. Players are matched to it by GUID. |
| `hulls*`, `packages*`, `stratagems*`, `assignments*` | Each player is sent **their own side's** as a briefing (pause menu, mission info). The other side's never leaves the server. Hulls are also the allowance the vehicle count is compared with. |
| `site` | The objective as `<name>|<x>|<z>|<radius>` in meters. Used only with *Run Battlefield* on. Empty when the sector has none. |
| `spawnBlufor`, `spawnOpfor` | Where each side starts, as `<x>|<z>`. The side's spawn point moves to clear ground within 40 m. Empty leaves the mission's own. |
| `secondaries*` | One vanilla task each for that side (two at most), failed at the AAR unless the GM marks it achieved. |

Failure handling: no key, an unreadable answer or a 4xx gives up at once; no answer or a 5xx is tried
three times (5 s, then 15 s apart). After that, or on `"active": false`, the component's *fallback*
attribute decides the grid (whole terrain to one side, or no territory) and **no result is uploaded**.

## POST /campaign/result

Sent once: the moment the objective decides the battle (*Run Battlefield* on), otherwise three seconds
after the mission enters the AAR state (or at game mode end if it never does). If an admin ends the
mission with another winner than the objective gave, it is sent again with theirs. Only sent for a
battle the website handed out.

While the round is live the same report also goes out every three minutes with `"partial": true` and
`winner` empty. The website shows it to the GM as a round in progress. It never takes the place of a
finished report; the answer is then `200 { "success": true, "ignored": true }`.

```json
{
  "v": 2,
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
  "mission": "COA TVT98 Ridge Line",
  "hullsFielded": { "BLUFOR": { "apc": 2 }, "OPFOR": {} },
  "hullsLost": { "BLUFOR": { "apc": 1 }, "OPFOR": {} },
  "secondaries": { "BLUFOR": 1, "OPFOR": 0 },
  "stratagemsUsed": { "BLUFOR": ["recon"], "OPFOR": [] },
  "fortifyUsed": { "BLUFOR": 0, "OPFOR": 145 }
}
```

| Field | Meaning |
|---|---|
| `sessionId` | `<scenario GUID>_<startedAt>_<4 hex>`, unique per round. A repeat POST of the same id replaces the report. |
| `partial` | `true` on a checkpoint of a round still being played. Left out of the final report. |
| `winner` | What `CRF_LoggingManager` holds: `"BLUFOR"`, `"OPFOR"`, `"DRAW"`, or `""` when the mission ended without a result. (`"INDFOR"`/`"CIV"` are possible if an admin picks them.) |
| `endReason` | The logging manager's method: `automatic`, `manual`, `timeout`, or the admin's result line. |
| `territory` | The whole grid as the round ended. Squares outside `playSectors` are unchanged by the game, and the website does not trust them anyway. |
| `ticketsUsedBlufor`, `ticketsUsedOpfor` | Tickets at round live minus tickets left. **Left out** when tickets are unlimited or the mission uses per-slot respawns. |
| `playersBlufor`, `playersOpfor` | Players slotted on each side when the round went live. |
| `deathsBlufor`, `deathsOpfor` | Player deaths per side while the round was live. Always sent. |
| `sectorShareBlufor`, `sectorShareOpfor` | Share (0-1) of the battle sector's squares each side holds at the end. Left out without `sectorRuns`. |
| `startedAt`, `endedAt` | Unix seconds: round live, and the moment the report was built. |
| `hullsFielded` | v2. Vehicles each side put in the field, by class. Only classes with a count appear. |
| `hullsLost` | v2. Fielded vehicles destroyed before the round ended, by class. The website caps each at the hulls committed. |
| `secondaries` | v2. Secondary objectives the GM marked achieved, 0 to 2 a side. |
| `stratagemsUsed` | v2. Stratagem keys each side used, or the GM noted as applied. |
| `fortifyUsed` | v2. Fortify points each side spent. The website returns the rest of the reserved budget as Supply. **Left out** when the mission has no Fortify budgets, and then nothing is returned unless the GM enters a figure. |

The v2 fields prefill the GM's result form on the website. The GM can change every one of them
before applying, and they are also what is used when the GM applies the result with only a winner.

Answers: `200 { "success": true }`. A 4xx is not retried; no answer or a 5xx is retried up to four
times (5 s, 15 s, 45 s apart). The same JSON is always written first to
`$profile:campaign/<sessionId>.json` on the game server, so a lost upload can be entered by hand.

The GM confirms the report on the website before it is applied to the campaign.

## What the game does with a side's force

| | |
|---|---|
| Tickets | Set as each side's respawn tickets (team respawn mode). |
| Roster | A matched player's briefing opens with their slot and element, and lists what was assigned to their element first. A player who slots on the side the roster does not have them on gets a popup, and the game masters are told once. `/campaign roster` gives the count. A player without a saved GUID is never refused anything. |
| Vehicles | Zeus places them. A vehicle belongs to the side its faction matches, or to the side of the first player who gets in, and counts as fielded from then. Destroyed while fielded is a lost hull. Checked every 5 s. Going over the commitment is logged as a warning, shown in `/campaign`, and sent as a hint to everyone with the Game Master editor open. |
| Vehicle classes | A best guess: helicopter with the armed label and without the large passenger label is `attackHelo`, other helicopters `transportHelo`; tracked and typed APC is `ifv`, other tracked `tank`; wheeled and typed APC is `apc`; other wheeled goes by its vehicle type: command truck is `msp`, repair is `repairTruck`, fuel truck is `fuelTruck`, supply truck or arsenal is `ammoTruck` (the repairing, refueling and rearming labels count too), then `gunTruck` when armed, `truck` when typed as a truck, else `light`. Static weapons and planes are not counted. |
| Weapon packages | Listed in the side's briefing. Five seconds after the battle loads, a supply cache appears 6 m east of each side's first spawn point holding the items of every committed package, once for each package committed. The items come from the component's *Package items* list. A package with no items set for a side is left to the game master, who is told and sees it under "Yours to hand out" in `/campaign`. |
| Fortify budget | The points the defender reserved become its budget in the Fortify system ([guide](../MissionMaking/CRF_FORTIFY_GUIDE.md)). Each 100 points is one `fortification` package, which puts two Fortify Hammers in the supply cache. Building is open during safe start. The mission needs a `CRF_FortifyManagerComponent` with a budget entry for each side, at 0 points; without one the game masters are told to build it. |
| Recon flyover | Runs by itself when the round goes live: the enemy's positions, rounded to 100 m, on the side's map for five minutes. |
| Reserve wave | `/campaign reserve <side>`: every dead player of the side respawns at once, at no ticket cost. Once. |
| Off-map fire mission | `/campaign fire <side> <east> <north>`: twelve 82 mm rounds within 60 m of the grid, 20 s after the side is told. Once. |
| Forward deployment | `/campaign forward <side> <east> <north>` before the round is live: the side's spawn point, its supply cache and every player on foot move to the grid. The grid must be within 300 m of the spawn, on land and more than 100 m from the enemy. Vehicles stay where Zeus put them. Once. |
| Time and weather | `/campaign weather <side> <time> <state>` before the round is live, for the side that bought the choice: time as `0530`, state one of the terrain's own (clear, cloudy, overcast, rainy). Once. |
| Crash recovery | `/campaign resume` before the round is live (see below). Staff and GM only. |
| By hand | `/campaign applied <side> <weather|forward>` records either as used when the GM set it in the editor. |
| Secondary objectives | `/campaign sec <side> <1|2>` marks one achieved. |

`/campaign` alone shows both sides' forces, vehicle counts, stratagem states and secondaries. The
commands are for staff and anyone with the Game Master editor open; the server checks.

The rostered Company Commander of each side (rank `C`, matched by GUID) can use `/campaign` too. They
see their own side only and leave the side out: `/campaign reserve`, `/campaign fire <east> <north>`,
`/campaign forward <east> <north>`, `/campaign weather <time> <state>`. Grids take 3,
4 or 5 digits each (100 m, 10 m, 1 m squares).

## The battlefield (*Run Battlefield*)

With this attribute on, the mission has no battle of its own and one mission serves the whole campaign
(`CRF_CampaignBattlefield`).

- When the website answers, each side's spawn point moves to its start position, facing the objective,
  and anyone who has already spawned is brought along. The game masters are told both grids.
- The objective belongs to the defender at the start. A side takes it with at least *min players* living
  players inside, outnumbering the other two to one, for *secure time*. A side with fewer left alive
  needs all of them.
- The attacker wins by owning it for *hold minutes* without a break, or by owning it when time runs out.
  The defender wins by owning it when time runs out. A side with no tickets left and nobody alive for a
  minute loses, as long as both sides had players.
- The clock is the Lobby's mission timer. A mission without a time limit uses *battle minutes*.
- When the battle is decided it is announced, the ground and the losses are final and the result is sent.
  The mission goes on until an admin ends it.

## Crash recovery

The server saves the battle every minute while the round is live, in turn to
`$profile:campaign/checkpoint_a.json` and `checkpoint_b.json` (`CRF_CampaignCheckpoint`). The newest
whole file counts.

After a crash, start the same mission again. If the battle has an unfinished round saved within the last
twelve hours, the game masters are told and `/campaign` shows it. `/campaign resume`, before the round
goes live, puts back:

- the ground, the respawn tickets left, and the tickets, deaths and hulls already lost
- the secondaries achieved and the stratagems used
- who owns the objective, for how long, and the time left (five minutes at least)
- both spawn points, the hour and the weather

Players start from their side's spawn point with fresh kit, the supply caches are full again, and the
game master places the vehicles that were still alive. Fortifications are gone too, so the defender gets its
whole Fortify budget back to rebuild with before going live. The final report keeps the interrupted round's
`sessionId`. Going live without resuming plays the battle from the start and keeps the old files as
`interrupted_<sessionId>_a.json` and `_b.json`.

If the server's disk is lost as well, the last partial report on the website shows how the battle stood.

## Putting it on a mission

`COA TVT127 Harvest Red` (`tanaka_tvt_harvestred`, Chernarus) is the campaign's own mission, generated
from `specs/harvestred.toml` in CRF-MissionKit. Any other TvT mission can carry the component too:


1. Open the mission's game mode entity and add the component **CRF_CampaignComponent** (category
   *Game Mode Component*) beside the mode's own component. The game mode entity already has the
   `RplComponent` it needs.
2. Set *BLUFOR key* and *OPFOR key* if the mission's faction keys differ from `BLUFOR`/`OPFOR`.
3. Choose the *fallback* for when the website has no battle: whole terrain to OPFOR (default), to
   BLUFOR, or off.
4. Under *Campaign - Weapon Packages*, add an entry for each package the mission should hand out:
   its key (`mg`, `marksman`, `lat`, `mat`, `hmg`, `aa`, `engineers`, `fortification`, `mortar`) and
   the item prefabs one package gives each side. List an item once for each one wanted.
5. To let the defender build, add **CRF_FortifyManagerComponent** with a budget of 0 points for each side.
6. Leave *Run Battlefield* off when the mission has its own game mode. That mode then decides the winner,
   and the component tracks the ground and the losses.

Other modes can read the grid through `CRF_CampaignComponent.GetInstance()`:
`GetOwnerAt(position)` / `GetOwnerKeyAt(position)` anywhere, and on the server
`GetSectorShare(sectorIndex, side)` with `GetBattleSectorIndex()`. A mode that can tell on its own that a
secondary objective was achieved calls `GetOperations().CompleteSecondary(side, number)` on the server.

## Scripts

| File | What it holds |
|---|---|
| `CRF_CampaignComponent.c` | The game mode component: the battle, the round, the result, `/campaign` |
| `CRF_CampaignApi.c` | The two website calls and the battle as parsed |
| `CRF_CampaignBattlefield.c` | Spawn placement, the objective and the battle's clock |
| `CRF_CampaignCheckpoint.c` | The state on disk and what `/campaign resume` reads back |
| `CRF_CampaignForce.c` | One side's committed force and its briefing lines |
| `CRF_CampaignOperations.c` | Briefings, secondary objectives, stratagems, supply caches, forward deployment, time and weather, the chat command and its server check |
| `CRF_CampaignRoster.c` | The roster as parsed, GUID matching, and the package items config class |
| `CRF_CampaignVehicles.c` | Vehicles fielded and lost |
| `CRF_CampaignFrontline.c`, `CRF_CampaignTerritory.c`, `CRF_CampaignFrontlineMap.c`, `CRF_CampaignBehindLines.c` | The ground |

## Rehearsal before battle 1

1. On the website, set *Battle mission* to `COA TVT127 Harvest Red`, commit a force for each side and lock
   the battle.
2. Start the mission with a few players on each side. Check both start grids, the objective on the map, the
   supply caches and `/campaign`.
3. Go live, take some squares, lose a vehicle, and wait two minutes. Kill the server process, start the
   mission again and type `/campaign resume`. Ground, tickets, losses and clock should be as they were.
4. Let the battle be decided, end the mission, then check and apply the result on the Game Master page.
5. Run battle 2 the same way. Its map should open on the ground battle 1 ended with.
6. Use *Step back* on the Game Master page until the campaign is at battle 1 again.
