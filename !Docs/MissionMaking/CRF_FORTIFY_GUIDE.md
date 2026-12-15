# Fortify – Mission Maker Guide

**Fortify** lets players build fortifications with a **Fortify Hammer**. Each side shares one budget of points, every object costs points, and players place objects where they aim. By default building is open during SafeStart only.

---

## Setup

### 1. Add the component

Add **`CRF_FortifyManagerComponent`** to the `COA_Lobby` gamemode entity in your mission.

### 2. Give each side a budget

Under **Budgets**, add one entry per side that may fortify.

| Attribute | Meaning |
|---|---|
| **Faction Key** | The side the budget belongs to, for example `BLUFOR`, `OPFOR` or `INDFOR`. A side without an entry cannot fortify. |
| **Budget** | Points the whole side shares. |
| **Area Entity Name** | Optional. Name of an entity in your world. The side can then only build within **Area Radius** of it. Leave empty to allow building anywhere. |
| **Area Radius** | Radius around the area entity, in metres. |

### 3. Give players the hammer

Add the hammer to a gearscript as a `COA_Inventory_Item`:

```
m_sItemPrefab "{C0A11F0271F1C001}Prefabs/Items/Equipment/Tools/CRF_FortifyHammer.et"
m_iItemCount 1
```

Only players carrying a hammer can build, so the roles you give it to are your builders.

---

## Component options

| Attribute | Default | Meaning |
|---|---|---|
| **Object List** | `CRF_FortifyObjects_Default.conf` | The objects players can build and what each costs. |
| **More Object Lists** | empty | Further lists added after **Object List**, to combine categories. An object already in an earlier list is not added twice. |
| **Extra Objects** | empty | Objects for this mission only, added after the ones from the list. |
| **Safestart Only** | on | Building and removing stop when SafeStart ends. Untick it to keep fortifying open for the whole mission. |
| **Build Time Per Point Safestart** | 0 | Build time during SafeStart, in seconds per point of the object's cost. 0 means instant. |
| **Build Time Per Point Live** | 1 | Build time after SafeStart, in seconds per point of the object's cost. It only applies with **Safestart Only** unticked. |
| **Build Time Max** | 120 | Longest any object takes to build, in seconds. 0 removes the cap. |

Build time scales with cost. At 1 second per point, a 5 point sandbag takes 5 seconds and the 80 point bunker takes 80 seconds. The fortify menu shows each object's build time under its name.
| **Refund Percent** | 100 | Share of an object's cost the side gets back when a player removes it with the hammer. |

With a build time above 0, a see-through copy of the object stands on the spot while it goes up, and the builder sees a progress bar with the seconds left. The builder has to stay alive and within 12 metres until it finishes. If they leave or die, the build stops and the points come back. The builder can also cancel it with the gadget key (**R**) while the hammer is in hand, which returns the full cost. A player builds one object at a time.

---

## The object list

The default list in `Configs/Fortify/CRF_FortifyObjects_Default.conf` holds 59 objects, including concrete pillboxes and bunkers: sandbags and sandbag bunkers, barbed wire, hedgehogs, dragon's teeth, dirt covers and piles, concrete panels, a roadblock, bar gate and stop sign, camo nets, a duckboard, three climbable ladders (3 m, 4.5 m and 6 m) and ten ready-made compositions (log barricades, wired sandbag walls, a sandbag tower, a guard tower, a bunker, a road barricade and a road checkpoint).

`Configs/Fortify` also has one list per category. Select one under **Object List** to limit a mission to it, and add others under **More Object Lists** to combine them.

| List | Contents |
|---|---|
| `CRF_FortifyObjects_Sandbags` | Every sandbag piece, the sandbag bunkers, the wired sandbag walls and the sandbag tower |
| `CRF_FortifyObjects_Trenches` | Dirt covers and dirt piles |
| `CRF_FortifyObjects_Trenches_ACE` | ACE Trenches personal trenches, trench segment and vehicle trench. Needs the ACE Trenches mod loaded; without it the list is empty. |
| `CRF_FortifyObjects_AntiVehicle` | Hedgehog, dragon's tooth, log barricades, roadblock, concrete panels, large dirt pile, road barricade |
| `CRF_FortifyObjects_Wire` | Barbed coil, knife rest and barbed tape |
| `CRF_FortifyObjects_Concealment` | Camo nets |
| `CRF_FortifyObjects_Checkpoint` | Roadblock, bar gate, stop sign, road barricade, road checkpoint, guard tower |
| `CRF_FortifyObjects_Access` | Duckboard and ladders |
| `CRF_FortifyObjects_Positions` | Sandbag bunkers, sandbag tower, guard tower, bunkers, concrete pillboxes, SPS concrete bunkers, road checkpoint |

To change a list, duplicate the config into your mission folder, edit your copy and select it under **Object List**. Each entry has these fields.

| Attribute | Meaning |
|---|---|
| **Prefab** | The object that gets placed. Use the editable prefabs that Game Master places (`PrefabsEditable/Auto/...`). They carry the replication component clients need to see the object. A prefab without one is refused and logged on the server. |
| **Green Prefab** | Optional. The same object in its green look. The default list sets it for every sandbag piece. Players switch between tan and green with the button at the bottom right of the fortify menu. Cost and limit are shared between the two looks. |
| **Name** | Name in the fortify menu. Leave empty to use the prefab's Game Master name. |
| **Cost** | Points one of these costs. |
| **Limit** | How many of these one side can have standing at once. 0 means no limit. |
| **Free Placement** | The object is held in the air where the player aims and can be placed there, level, without touching the ground. It may overlap other objects. The duckboard and the ladders use it, for walkways between roofs and ladders against walls. A ladder is held by its top, so aim at the ledge it should reach. |
| **Free Distance** | With Free Placement, how far in front of the player the object is held, in metres. It stops at the first surface in the way. |
| **Align To Surface** | Tilts the object to follow the ground. Turn it off for objects that should always stand upright. |

---

## How players use it

The keys below also show in the control hints at the bottom left of the screen while the hammer is in hand.

1. Take the Fortify Hammer in hand.
2. Press the gadget key (**R**) to open the fortify menu. It shows the side's budget and every object with its cost. The **LOOK: STANDARD / GREEN** button swaps the sandbag pieces to green and the concrete pillboxes to their camouflage paint.
3. Pick an object. A ghost of it follows your aim, up to 7 metres away. Green means it can be placed.
4. Turn it with the **mouse wheel** or the **left and right arrow keys**.
5. **Left click** to place it. Hold the click to place it where space is tight.
6. Press **R** again to put the ghost away.
7. Look at one of your side's fortifications and press **Delete** to remove it and get points back.

When SafeStart ends in a mission with **Safestart Only** on, the menu closes, the ghost disappears and the hammer stops working.
