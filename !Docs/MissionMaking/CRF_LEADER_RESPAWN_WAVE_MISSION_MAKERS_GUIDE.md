# CRF Leader Respawn Wave

Each side holds a number of respawn waves. The side's leader calls one from the radial menu, and every dead player on that side comes back at once. You decide how many waves a side starts with and what earns more: a timer, kills, casualties, or something the game mode does.

It is one component. A mission without it is unchanged.

**Status:** script compile and dedicated server checks pass. It has not been played with real players yet, so treat the radial menu entry and the messages as untested until it has.

## Setup

1. Open your mission's `_INIT` layer and select the `COA_Lobby` gamemode entity.
2. Add the component `CRF_LeaderRespawnWaveComponent`.
3. Save. With the default settings each side starts with 1 wave, holds 3 at most, and waits 120 seconds between calls. On a game mode that respawns both sides by itself, sides start with none and the mode gives them: see "Game modes that respawn automatically".

That is all for a basic mission. The settings and rules below are optional.

## What players see

- **The leader:** in the player radial menu, under **Support**, the entry `Call respawn wave (2)`. The number is the waves the side holds. Choosing it asks for confirmation, then the wave runs.
- **When the leader cannot call:** the entry stays but says why, for example `Respawn wave: none held` or `Respawn wave (2): ready in 45 s`. Choosing it does nothing.
- **Everyone else:** no entry. Every player slotted on the side, dead or alive, gets a message when the side gains a wave, naming the leader who can call it (`RESPAWN WAVE AVAILABLE`), and another when it is called, naming who called it (`RESPAWN WAVE CALLED`).
- **Admins:** each called wave is in the admin log.

## Who the leader is

On each side, the leader is the highest-ranking **living** player whose slot role is ticked in **Caller Roles**. Rank is the order of the role list (Company Commander first). Two players in the same role: the one higher up the slot list.

When that player dies, the next living player in a ticked role takes over. They hand it back when the higher leader is alive again. Untick **Pass Down When Dead** to keep it with the top leader only; then nobody can call a wave while that leader is dead.

A side with no living player in a ticked role cannot call a wave. A rule with the result "Fire the wave immediately" still works for it.

## Settings

| Setting | Description | Default |
|---|---|---|
| Sides | Sides that can hold and call waves. Untick a side to leave it out completely. | all four |
| Starting Waves | Waves each side holds when the round goes live (safe start ends). `-1` is automatic: 1 wave, or 0 on a game mode that respawns automatically (see below). `0` or more is used as typed. | `-1` |
| Max Waves | The most a side can hold. A wave earned at the maximum is lost. | `3` |
| Cooldown Seconds | Seconds a side waits after a call before the next one. | `120` |
| Caller Roles | Slot roles that can be the leader. | Company Commander, First Sergeant, Platoon Leader, Platoon Sergeant, Squad Lead |
| Pass Down When Dead | The next living leader can call when the one above is dead. | on |
| Rules | Extra ways to earn a wave. See below. | none |

## Rules

Each rule is one line: for this side, when this has happened this many times, do this.

| Rule setting | Description | Default |
|---|---|---|
| Side | The side the rule is for, or every side. | Every side |
| Event | What the rule counts. See the next table. | `ROUND_START` |
| Amount | How many, or minutes for a timer. | `1` |
| Repeat | Once, or again every time the amount is reached. | Once |
| Result | Give the leader one wave, or fire the wave immediately without the leader. | Give the leader one wave |
| Custom Event | Only for `CUSTOM_EVENT`: the event name. | empty |

| Event | Counts |
|---|---|
| `ROUND_START` | The round going live. Amount is not used. |
| `TIMER` | Amount minutes since the round went live. |
| `ENEMY_PLAYERS_KILLED` | Deaths of players on a side hostile to the rule's side, whoever or whatever killed them. |
| `OWN_CASUALTIES` | Deaths of players on the rule's side. |
| `CACHE_DESTROYED` | Caches destroyed in Cache Hunt. |
| `OBJECTIVE_FALLEN` | Objectives taken in Objective Chain. |
| `ZONE_CLEARED` | Zones cleared in Rush. |
| `CUSTOM_EVENT` | An event your own mission script raises with `CRF_GamemodeEvents.Fire("YourName");`. |

Only players count for kills and casualties. AI does not.

## Game modes that respawn automatically

Add the component. Nothing else.

Some game modes bring both sides' dead back by themselves at set moments. With the component on the mission that automatic respawn no longer happens. Each side it would have respawned gets one wave instead, for its leader to call when they choose. Sides start with no waves.

| Game mode | The leaders get a wave when |
|---|---|
| Cache Hunt | A cache is destroyed. |
| Rush | A zone is cleared. The respawn flags still move forward at once. |
| Insurgency | A phase is completed. |
| Objective Chain | An objective falls, if its "Respawn Dead On Complete" box is ticked. The respawn points still move at once. |
| Frontline | A zone is captured. |
| Seizing objective | An objective is seized. |
| Timed respawn component (`Quack_SpawnerComponent`) | Its timer runs out. |

- **A side you untick in Sides keeps the automatic respawn.**
- **Cache Hunt gives the waves whatever its "Respawn On Cache Destroyed" box says.**
- **Seizing objective missions start with 1 wave, not 0.** Set Starting Waves to `0` if you want none.
- **To start with a wave anyway,** set Starting Waves to `1`.

To change what the moment gives, add your own rule with that mode's event (`CACHE_DESTROYED`, `ZONE_CLEARED`, `OBJECTIVE_FALLEN`). As soon as one such rule exists, your rules replace the built-in wave. For example, a single rule with Side `BLUFOR`, Event `CACHE_DESTROYED`, Amount `1`, Repeat "Every time", gives only BLUFOR a wave per cache and the other side nothing.

These automatic respawns stay as they are, because the mode needs them:

| Game mode | Stays automatic | Why |
|---|---|---|
| Payload | Both sides at a checkpoint and when a side is wiped out | A wiped side has no living leader to call a wave. |
| Command Hunt | Both sides when the elimination starts | It is how that phase begins. |
| Gun Game, Tank Battle, Holdout | A single player's own respawn | They are not waves. |

## Example: a wave for every 10 enemy players killed

Add one rule:

| Rule setting | Value |
|---|---|
| Side | Every side |
| Event | `ENEMY_PLAYERS_KILLED` |
| Amount | `10` |
| Repeat | Every time the amount is reached again |
| Result | Give the leader one wave |

Each side counts on its own. When 10 of its enemies have died it earns a wave, and the count starts again.

## What a wave does

- **It ignores respawn settings.** A wave brings dead players back even when respawn is off or the side has 0 tickets. If the side has tickets, each returning player costs one as usual.
- **It respawns vehicles.** The side's destroyed vehicles from vehicle spawners set to respawn with the side come back too.
- **Everyone returns to the side's default spawn point.** If your game mode moves that point (Rush, Objective Chain, Payload), the wave uses the moved point.
- **Only dead players in a slot come back.** Spectators without a slot are not affected.

## Game modes

**Not supported.** Next to one of these the component switches itself off, writes a warning to the server log, and the mission plays as if it were not there:

| Game mode | Why |
|---|---|
| Evacuation | Players who withdrew are out of the round. A wave would bring them back to be counted again. |
| Slasher | Same for survivors who escaped. |
| The Turn | Same for players aboard the helicopter. |
| Prop Hunt | One life per round. |
| Up The River | It scripts its own waves, and a wave would respawn players inside the exfil area. |

**Works, with something to set:**

| Game mode | Set this |
|---|---|
| Command Hunt | Untick the command side in Sides, or captured commanders come back as ordinary fighters. |
| Hostage Rescue | Untick the hostage side (normally CIV), or rescued and dead hostages come back. |
| Fire Mission | With Prisoners on, untick the observer side. With it off, a returning team does not get its lost targets back. |
| High Value Target | Untick the target's side if a killed player target must stay dead. |
| Predator | Untick the predator's side (INDFOR by default). |
| Infection | Untick the infected side if dead infected should stay dead. A survivor killed by the infected still turns after a wave. |
| Casualty Counter | Respawned players count again when they die. Raise the limit if the counted side has waves. |
| Attrition | In STATIC mode a returning player's later deaths are not counted. Use DYNAMIC if they should be. |
| Area Timer, Hold And Relieve | Keep each side's default spawn point outside the zone, or a wave drops players straight into it. |
| Interdiction, Patrol, Radio Direction Finding, Holdout | These end when a side is wiped out. A wave fired by a rule can undo a wipe. Give that side few waves if the wipe should matter. |
| Rally, Rally Stage | A wave only returns crashed and finished drivers to the start as bystanders. Leave the component off. |

Every other CRF game mode works without changes: Cache Hunt, Capture The Flag, Dynamic Objective, Frontline, Insurgency, Objective Chain, Raid, Rush, Search And Destroy, Supply Extraction, Gun Game, Looter, Payload and Tank Battle.

## Limits

- **Four sides only.** BLUFOR, OPFOR, INDFOR and CIV.
- **The radial menu shows the state at the moment it opens.** A cooldown shown there does not count down while the menu is open.
- **Waves are per side, not per squad.** One call brings back the whole side.
