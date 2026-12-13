# Fire Mission: mission maker's guide

`CRF_FireMissionGamemodeComponent` (Scripts/Game/GameMode/FireMission). Reference mission: tanaKa- TVT80 Shining Brass (Khanh Trung).

## What it does

Observer teams each have targets that only their own team gets on the map. A second faction on their side has the artillery and sees none of the targets, so every target has to be found by its team and sent to the guns by radio. A target is destroyed by shells landing close to it. An optional third faction owns the sites and hunts the teams.

| Side | Setting | Wins when |
| --- | --- | --- |
| Observers | `m_sObserverFaction` | the needed number of targets is destroyed |
| Guns | `m_sGunFaction` | with the observers |
| Enemy | `m_sEnemyFaction` (may be empty) | too few targets can still be destroyed, or the clock runs out |

The mode never ends the round. It announces the first result, logs it to the admins, and an admin ends the mission.

## Setup

1. Add `CRF_FireMissionGamemodeComponent` to the COA_Lobby gamemode entity.
2. Make the observer and gun factions friendly to each other in the faction manager.
3. Give every observer team its own group. The group callsign is how the mode tells the teams apart.
4. Place a named entity at each target and build something recognisable around it.
5. Add one entry to **Targets** per target:
   - **Entity Name**: the named entity.
   - **Team**: the start of the team's group callsign (`RT ASP`). Leave it empty for a target every observer sees.
   - **Label**: what the team is told to look for (`Fuel dump`).
6. Give the gun faction turret artillery (howitzers, crewed mortars), ammunition and a ballistic table, and both factions radios.

## Settings

| Setting | Default | Meaning |
| --- | --- | --- |
| Targets To Win | 0 | Destroyed targets needed. 0 means every target in play. |
| Hit Radius | 30 | A shell landing within this many metres of the target entity is a hit. Height is ignored. |
| Hits To Destroy | 3 | Hits that destroy a target. |
| Turrets Only | on | Only shells fired from a turret seat are followed. |
| Report Hits | on | The target's team gets a hint for every hit. |
| Destroyed Effect | huge bomb | Spawned on a destroyed target. Empty for nothing. |
| Search Radius | 150 | Radius of the circle a team gets for each target. The target is somewhere inside. 0 gives the exact spot. |
| Show Targets To Enemy | on | The enemy faction sees every site at its exact spot. |
| Time Limit Minutes | 60 | The enemy faction wins when it runs out. 0 for no clock. |

## Rules worth knowing

- Only shells fired by gun faction players count. Grenades, charges and the observers' own weapons do nothing to a target.
- A team with nobody alive loses its open targets, because nobody else can see them. With respawns on, a team that comes back does not get them back.
- A team nobody slotted when the round goes live is left out together with its targets, and the number needed is capped at the targets in play.
- Target positions are replicated to every client and each client draws only its own. Treat them like any other map marker, not as protected data.
- Every shell is written to the server log with its distance to the nearest open target (`[CRF_FireMission] Shell by ... landed at ..., N m from '...'`). Use those lines to tune the hit radius.
