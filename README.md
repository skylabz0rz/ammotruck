# M923A Ammo Truck | Dirt Town Blasting 0.8.50

On Steam Workshop, subscribe to the [M923A Ammo Truck and Blasting Field Gear](https://steamcommunity.com/sharedfiles/filedetails/?id=3864886982) for the vehicles and attachments. The [Blasting Field Demo map](https://steamcommunity.com/sharedfiles/filedetails/?id=3864887748) is a separate subscription. For the single-player cargo console, animated unloading, and blast effects, use the plugin setup below.

Requires Dirt Town Steam public build `8bc760ee0dcf` (Steam build 27535554).
Install [Dirt Town Mod Loader](https://github.com/veilednet/DirtTownModLoader/releases/tag/v4.1.7) separately. Version 4.1.7 supports this public game build.
The ZIP includes the blasting plugin, the native Field Gear package and a separate
**Blasting Field Demo** site with a stock Forward Station and a test ridge.
Open the new site from the site register. It has its own save.

[Download the complete 0.8.50 mod](https://github.com/skylabz0rz/ammotruck/releases/download/v0.8.50/Dirt-Town-Blasting-0.8.50.zip).

## Using the field gear

Order the **100 lb supply crate** or **500 lb supply crate** under **Attachments**
and the **M923A 5-Ton Ammo Truck** under **Machines** at the Forward Station.
Press **F** beside a crate to dispense its bomb size. Use the crates' tow eyes
to move them or secure them as cargo.

The green-screen console is on the rear driver-side cargo wall. Stand beside
the panel and press **F**, or press **K** from the driver’s seat. The colored
wire sockets are below the screen.
Press **P** to set or release the parking brake. The driving controls show the
current brake state.
The screen shows site detections, linked charges,
the length of plugged-in leads, and the state of each row. Use **Arm sequence**
when the truck's connections and delays are ready, then **Fire sequence**.
The paper **Manifest** shows a thumbnail for each item. Choose **Surface**,
**Existing hole**, or **Drill & lower** on a bomb's row, or **Unload** for other
gear. The Manifest requires the truck's parking brake. The truck can unload either
bomb size, a portable plunger, a digital det box, or a wire spool behind the tailgate.
The truck can unload repeatedly onto the same spot. A site can hold 16 live
surplus bombs and 16 portable detonators.
Supplies dispensed by a crate or truck have their own limits, separate from
the Forward Station's attachment quota.
Each portable detonator has its own connections and can be used on foot.
During unloading the container doors swing out and the tailgate lowers. The
ceiling hoist extends with the item, lowers it onto the ground, winds up the
hook, and retracts. Keep the truck parked until the doors close. Moving the
truck or releasing its parking brake interrupts unloading and stows the rig.
**Surface** lays the bomb flat. **Existing hole** skips the auger and lowers
the bomb tail-first into an opening under the boom. Both ends hang from visible
slings. The tail lowers first until the bomb is upright, then both ends descend
together. The crane can pay out
10.8 m of cable. **Drill & lower** extends the roof tray and swings the auger
up and over the tail. The drive head stays attached to the telescoping mast
as it cuts the bore. If the auger touches terrain before it starts spinning,
it returns to its roof mount.
A bomb can contact terrain while it is still on the hoist. If it hits early,
it slips from the slings and tumbles as the hoist stows. An early strike has
a 4% chance of setting off the in-game charge.
Each bumper has two individually selectable winch attachment eyes.
The front bumper has a powered winch. Take its hook on foot, aim at an
attachment point or tree, and left-click to attach. Use X to reel in
and Z to pay out from the cab or the native winch remote.
The truck uses Dirt Town's native rig for wheel rotation, front steering,
suspension motion and three spinning driveshafts, including the inter-axle
shaft on the rear tandem. The front leaf springs are pinned to chassis
hangers and follow their axle saddles through suspension travel.

1. Open the Forward Station trailer's own menu and select **Attachments**.
   Order a **Blast plunger** or **Digital det box** and a **Wire spool**.
   The **Surplus 100 lb bomb** and **Surplus 500 lb bomb** are in the same list.
2. Aim at the 100 lb bomb on foot and use the game's boulder interaction key
   to pick it up or drop it. The prompts use your current game binding. The
   500 lb bomb is too heavy to carry. Use the stock Tow Chain tool on the eye
   on top of its casing to move it.
   Use **F** for the spool's pickup and for set-down actions. To pick up a
   placed plunger, press **F** to open it and select **Pick up plunger**. The
   digital detonator has a **Pick up box** button in its interface.
3. Pick up a spool with **F**. With your hands or the dynamite slot selected,
   aim at a nearby placed charge and left-click.
   Press **Tab** to cycle through available wire groups. You can move a loose
   lead to another free group before plugging it in. Each additional charge
   joins the selected lead in the order you clicked it. The wire follows the free end
   back to the spool in your hands. A surplus bomb connects at its nose.
4. To continue with another spool, set a spare one on the ground along the
   route. Approach it with the active spool and use **Join wire spool**.
   The first spool stays in the string, and you
   continue with the second. Picking up a joined spool disconnects the part of
   that row beyond the splice. At the Forward Station, open **Ctrl+K** and use
   **Deploy spare spool** if you need more than the station's catalog spool.
5. Return to the detonator with the spool. Aim and left-click or press **F**
   when **Plug lead into detonator** appears. Open the detonator for its controls.
   If both box and wire actions appear, use the game's **Next action** binding
   to switch between them. You can use **Take** in the box to select a specific
   row. Drag each plug to its port. At the digital det box, adjust
   row delays and choose **Fire sequence**. For a blast plunger, drag the
   T-handle all the way down to fire its connected rows together. Plugged
   leads stay attached when you carry and set down either detonator.
   Distance from the player to a wired charge does not block either detonator.
   Both detonators have a **Hold siren** button. Hold it down to wind up the
   warning siren. It slows to a stop when you release it.

Dropping the 100 lb bomb, letting the 500 lb bomb fall from a lift, or driving
over either can detonate it. A drop uses the mesh's fall against the terrain.
A run-over checks once as the vehicle you're driving reaches the bomb. The
500 lb bomb applies its larger in-game blast to both rock and the soil crater.
Surplus blasts can knock an on-foot player into a ragdoll and send nearby
vehicles and loose objects tumbling. At the same distance, heavier bodies get
less shove and lift. Lighter props spin more than truck chassis. A nearby
500 lb blast can still roll a truck. Both surplus blasts sweep dust and clods
outward along the terrain. The larger blast also bends nearby trees away from
the passing wave, then they spring back.

## Truck flyover

Open **Command** on the truck computer and enter **12345**. Type
`airstrike`, choose **100 lb** or **500 lb**, and set a count from 1 to 16.
Select **Plan on Escape map**, then press **Esc** to open the game's map.
Hold the left mouse button and drag across the map to draw the route. The
amber dots mark where the aircraft releases each bomb. Select **Request flyover**
on the map, then close the Escape menu. The aircraft reaches the route after
45 seconds of gameplay and completes the pass within a minute. The bombs
carry forward momentum and fall under gravity until they hit terrain or a
solid object. Only one flyover can run at a time.

## Field Howitzer

Order the **Field Howitzer** from the Forward Station. The M923A's rear
pin hitch starts lowered. In the cab, hold **J** to lower it or **U** to raise
it while uncoupled. Align the pin with the trailer eye and use **T** to hitch
or unhitch the trailer.
The trailer also has two rear recovery eyes for tow chains.
Walk up to the middle of the trailer's rear and use **Deploy stabilizer
legs** to swing both footpads out. Use **Fold stabilizer legs** at the same
control before towing.

Set the truck's parking brake and unload a **Quarry howitzer round** from
its **Manifest**. Pick up the round with the field interaction key, walk
beside the howitzer and choose **Load quarry round**. Open the howitzer
controls from either side of the parked trailer to aim and fire. Load a
fresh round after each shot. The quarry round is a fictional in-game item
with a visible flight, impact blast and terrain effect.

Click the targeting computer's **Terrain map** to place a marker. Use the
mouse wheel to zoom, right-drag to pan, **Fit site** to show the entire map,
and **Recenter** to return to the trailer. Use **Fit site** or **Pick on Escape
map** for distant markers. The carriage can turn through a full circle. For
manual aiming, **Map-wide** power scales to the remaining map in the barrel’s
direction. Select **Short**, **Standard**, or **Long** for local shots.
Choose **High arc** to lob a round over nearby terrain or **Low arc** for a flatter
shot. The green dot marks the predicted impact and the amber cross marks
your target. The **Flight profile** shows the terrain and where the current
shot stops. You can adjust traverse, elevation and power manually, or use
**Pick on Escape map** to place a marker on Dirt Town's site map.

The barrel slews and elevates to the computer's setting before firing. A
shot closes the controls and kicks the tube back. Muzzle smoke lingers
while a fading trail marks the round's actual path.

The box, spools and surplus bombs use game-native 3D meshes and collision
bodies. The mod handles picking up, carrying and connecting them. Wire routing
uses a terrain-following cable simulation. Vehicles and terrain hide cord
behind them. Wiring assignments last for the
current site session. The mod raises the stock TNT cap to 48 and supports
up to 16 surplus bombs and 16 spools.

## Installation

Close Dirt Town, install the compatible loader, and extract the mod ZIP into the game folder beside `dirttown.exe`. The ZIP includes both
'mods/dirt_town_blasting' and 'mods/blasting_field_assets'. The loader copies
the native item package and demo site into the local game profile on restart.

## Build

Use the matching Mod Loader 4.0.6 SDK and Dear ImGui checkout. Run
'build.bat SDK_ROOT IMGUI_ROOT BUILD_ROOT' with the Visual Studio x64 toolchain.
The generated meshes are included. Run 'python build_models.py SDK_ROOT' to
regenerate them with the SDK OBJ converter.
