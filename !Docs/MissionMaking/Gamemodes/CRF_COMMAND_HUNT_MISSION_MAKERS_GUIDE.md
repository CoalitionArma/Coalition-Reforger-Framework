# CRF Command Hunt Gamemode

One side hunts the other side's player commanders. The hunted side wires its command posts together with Coalition VON field telephones.

Component: `CRF_CommandHuntGamemodeComponent` (`Scripts/Game/GameMode/CommandHunt/`).
No mission in this repository uses the mode at the moment. The original, Switchboard (Khanh Trung), was removed in December 2026 and is still in git history.

> The component puts nothing on the map. Add `CRF_HighValueTargetGamemodeManager` with PLAYER entries on the same prefab for the periodic commander markers ([HVT guide](CRF_HVT_MISSION_MAKERS_GUIDE.md)).

---

## Rules

| Result | Condition |
|--------|-----------|
| Hunters win | **Captures To Win** commanders are brought to the holding area alive |
| Elimination | Every command post has been on one telephone circuit for **Network Hold Seconds**. The dead of both sides respawn (captured commanders too), the clock stops, captures stop, and the side that is wiped out loses. With **Elimination After Link** off, the command faction wins here instead |
| Command faction wins | So many commanders died that the hunters can't reach their number |
| Draw | **Time Limit Minutes** pass with none of the above |

- A commander is a player of the command faction on a slot whose character prefab is **Commander Prefab**. They are counted when the round goes live. A late joiner on such a slot is added.
- A living commander inside the holding radius is captured: they leave the round alive and go to spectator.
- A command post is linked when the telephone at it shares a circuit with the telephone at another post. That takes whole phone line between them. A route through other telephones counts. A cut line breaks the circuit until it is repaired.
- The mode never ends the round. The first result is final: it is shown to everyone and logged to the admins, and an admin ends the mission.
- Only players count. AI is ignored.

---

## Quick Setup

1. Add `CRF_CommandHuntGamemodeComponent` to the **COA_Lobby** game mode entity.
2. Give the command faction its commander slots on one role nobody else on that faction uses (the reference mission uses `COMPANY_COMMANDER`). Set **Commander Prefab** to that role's character prefab.
3. Place a named entity at the holding area and enter its name in **Holding Area Name**.
4. At every command post place a named entity and a telephone (`Telephone_Khaki.et` or `FieldTelephone_01.et` from Coalition VON, pre-wired network 0). Add the entity names to **Command Post Names**.
5. Give the command faction phone line spools: `CRF_PhoneLineSpoolCrate.et` holds 8.
6. Add the HVT manager for the map markers (see below).

---

## Settings

| Setting | Description | Default |
|---------|-------------|---------|
| Hunter Faction | Faction key of the side that captures | BLUFOR |
| Command Faction | Faction key of the side with the commanders and posts | OPFOR |
| Commander Prefab | Character prefab of the commander slots | COA_COY.et |
| Captures To Win | Captures the hunters need. 0 means every commander slotted at round live | 2 |
| Holding Area Name | Entity at the holding area | hunt_holding_area |
| Holding Radius | Metres from that entity, height ignored | 30 |
| Command Post Names | Entities at the command posts (two or more) | empty |
| Post Radius | Metres from a post entity its telephone has to be within | 15 |
| Network Hold Seconds | Seconds all posts have to stay on one circuit | 60 |
| Elimination After Link | Linking every post respawns both sides and starts the elimination. Off: linking wins the round for the command faction | on |
| Report Network To Hunters | Hunters get a hint with the linked count when it changes | on |
| Time Limit Minutes | Minutes from round live to a draw. 0 turns the clock off | 75 |

---

## Commander markers (HVT manager)

Add `CRF_HighValueTargetGamemodeManager` with one PLAYER entry per commander slot. Every entry uses the commander prefab and the command faction, and its own transponder entity.

| HVT setting | Value in the reference mission |
|-------------|--------------------------------|
| Time Between Pings | 420 (7 minutes) |
| Initial Ping | on |
| Filter Faction / Searcher Faction Key | on / BLUFOR |
| Update Defender | on (with the filter on, the hint goes to the searchers) |

---

## What players see

- A popup with their objective when the round goes live.
- Hints for a capture, a commander's death and every change in the number of linked posts.
- One task per side in the task list. Tasks carry no positions.
- Pause menu mission info: captures, deaths, linked posts and the clock. The linked count is hidden from the hunters when **Report Network To Hunters** is off.

---

## Notes

- Phone wire is laid with a spool held in the hand and cut with an entrenching tool. One spool is 500 m by default (`CVON_TelephoneNetworkComponent`).
- A movable telephone (`FieldTelephone_01.et`) only counts for a post while it lies within the post radius.
- The hunters are never told where the command posts are. Mark them for the command faction with faction-limited markers.
- A commander who disconnects stays counted and can't be captured. The hunters still need their number from the rest.
