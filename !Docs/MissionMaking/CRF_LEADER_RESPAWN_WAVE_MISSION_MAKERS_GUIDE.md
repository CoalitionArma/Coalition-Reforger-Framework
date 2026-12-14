# CRF Leader Respawn Wave

Each side holds a number of respawn waves. The side's leader calls one from the radial menu, and every dead player on that side comes back at once. You decide how many waves a side starts with and what earns more: a timer, kills, casualties, or something the game mode does.

It is one component. A mission without it is unchanged.

**Status:** script compile and dedicated server checks pass. It has not been played with real players yet, so treat the radial menu entry and the messages as untested until it has.

## Setup

1. Open your mission's `_INIT` layer and select the `COA_Lobby` gamemode entity.
2. Add the component `CRF_LeaderRespawnWaveComponent`: press Add Component and type `RespawnWave` in the search box. Both components of this feature are listed under **CRF Respawn Wave**.
3. Turn the Lobby's own respawn off: in the Configure Settings plugin, untick Respawn. Leaders then decide when the dead come back. If you leave it on, dead players respawn by themselves as usual and a leader's wave has little or nothing to bring back; the server log and the Mission QA Checklist both warn about it.
4. Save. With the default settings each side starts with 1 wave, holds 3 at most, and waits 120 seconds between calls. On a game mode that respawns both sides by itself, sides start with none and the mode gives them: see "Game modes that respawn automatically".

That is all for a basic mission. The settings and rules below are optional.

## What players see

- **The leader:** in the player radial menu, in its own **Command** category (rank chevrons over a pointing hand), the entry `Call Reinforcement wave (2)`. The number is the waves the side holds. Choosing it asks for confirmation, then the wave runs. When nobody on the side is dead the confirmation says so (`Nobody on your side is dead right now. Calling now only brings back destroyed vehicles and still uses one of your side's waves. Call anyway?`); the call still works.
- **When the leader cannot call:** the entry stays but says why, for example `Reinforcement wave: none held` or `Reinforcement wave (2): ready in 45 s`. Choosing it does nothing.
- **Everyone else:** no entry. Every player slotted on the side, dead or alive, gets a message when the side gains a wave, naming the leader who can call it (`REINFORCEMENTS AVAILABLE`), and another when it is called, naming who called it (`REINFORCEMENTS CALLED IN`).
- **Dead players:** when the side gains a wave, players who are dead and waiting get their own text in place of the standard one: `<leader> has a reinforcement wave available. You will respawn when they call it in.` With nobody up to call it: `Your side holds a reinforcement wave, but nobody is up to call it yet.` A player who dies while the side already holds a wave gets the same message on death. Unconscious players count as alive here. Dead players get every message of this feature in the hint box only, without the centre banner, so nothing covers the spectator screen's own header. Their hint stays up for 30 seconds instead of the usual 8. A hint sent in the first seconds after a death is sent once more 15 seconds after it, because the Lobby's one-time spectating tip for new players would otherwise replace it.
- **Admins:** each called wave is in the admin log.
- **New players:** the Lobby's one-time radial menu tip gains the sentence `Leaders can also give commands there, such as calling in a reinforcement wave.` on missions with the component.

## Who the leader is

On each side, the leader is the highest-ranking player who is **up** (alive, conscious and connected) and whose slot role is ticked in **Who Can Call**. Rank is the order of the role list (Company Commander first). Two players in the same role: the one higher up the slot list.

When that player dies, goes unconscious or disconnects, the next player in a ticked role who is up takes over. The wave goes back to the higher leader as soon as they are revived, respawn or reconnect. While the side holds a wave, each change is announced once: the new holder gets a personal message (`You now hold the reinforcement wave. ... Open the radial menu > Command to call it.`) and the whole side is told who holds it now. When no player in a ticked role is up, the highest-ranking player on the side who is up holds the wave, whatever their role (role order first, then slot order), until a leader is revived, respawns or reconnects. Untick **Pass Down** to keep it with the top leader only; then nobody can call a wave while that leader is down, and the side is told so.

A side with nobody up cannot call a wave; its waves stay banked until someone is up again. With Pass Down off, the same goes for a side whose top leader is down. A rule with the result "Fire the wave immediately" still works for it.

## Settings

| Setting | Description | Default |
|---|---|---|
| Sides | Sides that can hold and call waves. Untick a side to leave it out completely. | all four |
| Start Waves | Waves each side holds when the round goes live (safe start ends). `-1` is automatic: 1 wave, or 0 on a game mode that respawns automatically (see below). `0` or more is used as typed. | `-1` |
| Max Waves | The most a side can hold. A wave earned at the maximum is lost. | `3` |
| Cooldown | Seconds a side waits after a call before the next one. Never less than 3, so a double click cannot spend two waves. The wait is counted in whole seconds and never ends early, so it can run up to 1 second longer (a Cooldown of `0` is 3 to 4 seconds). | `120` |
| Who Can Call | Slot roles that can be the leader. | Company Commander, First Sergeant, Platoon Leader, Platoon Sergeant, Squad Lead |
| Pass Down | The next leader can call when the one above is dead, unconscious or disconnected. With no leader up, the highest-ranking player who is up can call. | on |
| Rules | Extra ways to earn a wave. See below. | none |

## Rules

Each rule is one line: for this side, when this has happened this many times, do this.

| Rule setting | Description | Default |
|---|---|---|
| Side | The side the rule is for, or every side. | Every side |
| Event | What the rule counts. See the next table. | Round start |
| Amount | How many, or minutes for a timer. | `1` |
| Repeat | Once, or again every time the amount is reached. | Once |
| Result | Give the leader one wave, or fire the wave immediately without the leader. | Give the leader one wave |
| Name | For Custom event: the event name. For Task completed (Task Creator): the task's Task Label. The rule's row in the list then reads, for example, `BLUFOR: Custom FuelTruck`. | empty |

| Event | Counts |
|---|---|
| Round start | The round going live. Amount is not used. |
| Timer (minutes) | Amount minutes since the round went live. |
| Enemy players killed | Deaths of players on a side hostile to the rule's side, whoever or whatever killed them. A side with nobody slotted counts nothing. |
| Own casualties | Deaths of players on the rule's side. |
| Cache destroyed (Cache Hunt) | Caches destroyed in Cache Hunt. |
| Objective fallen (Objective Chain) | Objectives taken in Objective Chain. |
| Zone cleared (Rush) | Zones cleared in Rush. |
| Custom event | A named event from a `CRF_RespawnWaveEventComponent` (see "Your own triggers, no scripting"). Type the same name in Name. A mission script can also raise one with `CRF_GamemodeEvents.Fire("YourName");`. |
| Task completed (Task Creator) | A Task Creator task being completed. Type the task's Task Label in Name. With Side on Every side, only the side that completed the task gets the result. |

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
- **Seizing objective missions start with 1 wave, not 0.** So does a mission whose timed respawn component is not on the `COA_Lobby` entity. Set Start Waves to `0` if you want none.
- **Cache Hunt with "respawn on cache destroyed" off:** sides ticked in Sides still get a wave per cache. A side you untick gets nothing, as without the component.
- **A rule for one side replaces the built-in wave for that side only.** The other side still gets its wave from the game mode.
- **To start with a wave anyway,** set Start Waves to `1`.

To change what the moment gives, add your own rule with that mode's event (Cache destroyed (Cache Hunt), Zone cleared (Rush), Objective fallen (Objective Chain)). As soon as one such rule exists, your rules replace the built-in wave. For example, a single rule with Side `BLUFOR`, Event Cache destroyed (Cache Hunt), Amount `1`, Repeat "Every time", gives only BLUFOR a wave per cache and the other side nothing.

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
| Event | Enemy players killed |
| Amount | `10` |
| Repeat | Every time the amount is reached again |
| Result | Give the leader one wave |

Each side counts on its own. When 10 of its enemies have died it earns a wave, and the count starts again.

## Your own triggers, no scripting

To give a wave when something of your own happens in the mission, add the component `CRF_RespawnWaveEventComponent` to an object or a trigger in the world. The mission still needs `CRF_LeaderRespawnWaveComponent` on `COA_Lobby`; without it these triggers do nothing and the server log says so once.

| Setting | Description | Default |
|---|---|---|
| Side | The side whose leader gets the wave. | Every side |
| Activated By | On a trigger only: whose players set it off. Only players count, never AI or empty vehicles. | Any player |
| Repeat | On a trigger only: once, or every time a player sets it off. | Once |
| Event Name | Leave empty to give the wave straight away. Type a name to hand it to a Custom event rule instead. | empty |

**Example: destroy this radio tower to give BLUFOR a wave**

1. Select the radio tower in the world. It must be an object that can be destroyed (it has a damage manager component).
2. Add the component `CRF_RespawnWaveEventComponent`.
3. Set Side to `BLUFOR`. Leave the rest.
4. Save. When the tower is destroyed, the BLUFOR leader gets one wave and BLUFOR is told.

**Example: when BLUFOR enters this area, give them a wave**

1. Place a trigger entity over the area (`SCR_BaseTriggerEntity` or one of its children). A new one does nothing until you set it up, so change these on the trigger, in this order:
   - **Trigger Shape Type:** `Sphere` (it starts on None).
   - **Sphere Radius:** the size of the area in metres, for example `50`.
   - **Draw Shape:** appears once the shape is Sphere. Tick it to see the area as a red wire sphere in the editor.
   - **Trigger Activation Type:** `All changes` (it starts on None, which never fires).
   - **Periodic Queries:** ticked.
   - **Update Period:** `1` (seconds between checks; 1 or more keeps it cheap).
   - **Classes Filter:** add one entry, `ChimeraCharacter`, so only characters are checked.
2. Add the component `CRF_RespawnWaveEventComponent` to the trigger.
3. Set Side to `BLUFOR` and Activated By to `BLUFOR`.
4. Save. The first BLUFOR player to enter gives BLUFOR one wave. With Repeat on "Every time", every player who enters gives one, so leave it on "Once" unless you want that.

**Example: a wave for every 3 fuel trucks destroyed**

1. Add `CRF_RespawnWaveEventComponent` to each truck. Set Event Name to `FuelTruck` on all of them.
2. On `CRF_LeaderRespawnWaveComponent` add one rule: Event Custom event, Name `FuelTruck`, Amount `3`, Repeat "Every time".

**Example: completing a Task Creator task gives a wave**

Add one rule: Event Task completed (Task Creator), Name set to the task's Task Label exactly as typed in the Task Creator, Amount `1`. The side that completes the task gets the wave.

Nothing is given before the round is live (safe start ended).

**Keep triggers cheap.** The component itself costs nothing while it waits: it does no checking of its own and only listens for the trigger or the object to report. The trigger entity does the area check, so set it up sensibly: give it an Update Period of 1 second or more, and let it look for characters only, not every object.

## What a wave does

- **It ignores respawn settings.** A wave brings dead players back even when respawn is off or the side has 0 tickets. If the side has tickets, each returning player costs one as usual.
- **It respawns vehicles.** The side's destroyed vehicles from vehicle spawners set to respawn with the side come back too. With team tickets, a vehicle comes back only when the side has at least its ticket cost; unlimited tickets and `0` (tickets not used) are always enough.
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
- **A side with no slots in the mission holds no waves.** It gets none at the start, from a rule or from the game mode.
- **No active spawn point for the side:** a call is refused and the side keeps the wave.
- **A Task completed or Custom event rule needs a Name.** With no Name it never happens, and the server log says so when the round goes live.
- **One round per mission load.** Waves, cooldowns and rule counts are not reset if a second round is started without reloading the mission.
- **Tickets:** with team tickets on, a wave uses one ticket per dead player like any Lobby respawn. If a wave brings back more dead than the side has tickets, they all come back and the side is left with 0 tickets, not unlimited.
- **Waves gained in the same moment are announced once**, with the total the side then holds.
- **After the round ends** no wave is given, announced or called.
- **The radial menu shows the state at the moment it opens.** A cooldown shown there does not count down while the menu is open.
- **Waves are per side, not per squad.** One call brings back the whole side.
