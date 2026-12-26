# FHALES 148 JEM

This is a modular Arma Reforger art asset based on the military [AN/PRC-148 JEM](https://www.thalesdsi.com/anprc148jem/). The [manufacturer's front and right view](https://www.thalesdsi.com/wp-content/uploads/2024/08/anprc-148-jem.jpg) guided the 5.8 Ah pack, keypad, exposed 22-contact interface and top profile. All branding and identification marks on the model are fictional. The contact plate stays open, with a Phillips screw in the center. There is no side handle or cover.

## Open the model

- [F148_JEM.blend](F148_JEM.blend) opens the detailed assembly with the long antenna and an example readout. It has 24 individually selectable meshes, packed textures and inspection cameras. Select `Frame` and press Numpad Period for a closer view. In collection 03, toggle both the eye and camera for each antenna. Hide both to expose the threads. Hide `AudioCap` to inspect the six-contact socket.
- [F148_Reforger.blend](F148_Reforger.blend) contains the optimized meshes, four levels of detail, collision box and 19-bone rig. The file opens on the receiver alone at LOD 0. Unhide `F148_Rig` and assign `F148_Controls_Preview` in the Action Editor to play frames 1–162 at 30 fps. Clear the action and reset the pose before exporting.
- [Reforger](Reforger/) holds the three unanimated FBX files and their PBR maps. Keep the `Data` folder beside the FBXs when moving them into an art project. The Blender files have their own packed copies.

Both scenes use meters. The pack base is at Z = 0. The inspection model faces −Y and the game source faces +Y. The [JEM dimensions](https://www.thalesdsi.com/wp-content/uploads/2020/10/Thales_ANPRC-148_JEM_V16_Data_Sheet_2020-09.pdf#page=2) give a nominal 214.4 × 66.8 × 38.6 mm envelope. The modeled cord reaches about 227 mm above the base. The [earlier product sheet](https://www.thalesdsi.com/wp-content/uploads/2018/05/MBITR.pdf) and product photograph guide the battery generation. The later sheet lists a 6.8 Ah pack.

## Attachment and movement

In the inspection file, move `F148_Root` to place the assembly. The antenna objects are children of `Socket_Antenna`. In the game source, align either antenna's base to `i_antenna` at **(0.01528, −0.00822, 0.20470) m** in radio space. The antenna points along +Z. Use unit scale and zero local rotation and translation. Preserve the socket bone during import even though it has no weighted vertices.

The [13.1-inch whip](https://device.report/m/ab3c23b3b8dcf394ee8f94b43081234d9582cd584c56d41a739f882473317f86.pdf#page=11) measures 332.74 mm from the seat to the tip. The installed assembly reaches 537.44 mm. The [JEM student guide](https://studylib.net/doc/27413356/an-prc-148-jem-student-guide-v10-1-.01.06) identifies the controls and the 6.6-inch short antenna, modeled at 167.64 mm.

| Part | Inspection file | Game rig |
| --- | --- | --- |
| Channel and volume | Rotate about each shaft with `R Z Z` | Rotate `i_channel01` and `i_volume` about local Y |
| Front keys | Press 0.78 mm toward +Y | `i_key_mode`, `i_key_group`, `i_key_escape`, `i_key_down`, `i_key_up`, `i_key_enter`, `i_key_alt` |
| Function keys and squelch disable | Press 0.64 mm toward +X | `i_side_function1`, `i_side_function2`, `i_side_squelch` |
| Push-to-talk | Press 0.91 mm toward +X | `i_side_ptt` |
| Upper interlock | Slide down 3.10 mm | `i_interlock` |
| Battery release | Slide up 2.08 mm | `i_batterylatch` |
| Pack and audio cap | Move `Battery` or `AudioCap` separately | `i_battery` and `i_audiocap` |

In Pose Mode each press or slide follows the bone's positive local Y axis. The rig uses one rigid weight per vertex. The side controls sit within 0.05 mm of the wall at rest. The ribbed battery release sits inside the rim. Recesses and travel are photo-based estimates for animation. The tether keeps a fixed drape with the cap. The pack has a movable pivot without a simulated twist-lock mechanism.

## Screen and PBR materials

The screen has its own two-triangle mesh and full 0–1 UVs at LODs 0–2. Assign `F148_LCD` for standby or `F148_LCD_On` for an example 80 × 32 dot readout. All three screen meshes can share the same future display material. The distant LOD folds a standby screen into the body texture.

For Workbench, assign the paired maps in `MatPBRBasic`. The FBX carries a relative base-color path. The packed normal and mask channels need their engine material slots. See [Reforger textures](https://community.bistudio.com/wiki/Arma_Reforger:Textures).

| Surface | Color and roughness | Normal, metal and occlusion |
| --- | --- | --- |
| Receiver and either antenna, 2048 × 2048 | `F148_BCR.tif` | `F148_NMO.tif` |
| LCD, 512 × 256 | `F148_LCD_BCR.tif` or `F148_LCD_On_BCR.tif` | `F148_LCD_NMO.tif` |

BCR stores sRGB color in RGB and roughness in alpha. Keep the surface opaque. NMO is linear data with DirectX normal X and Y in red and green, metalness in blue and ambient occlusion in alpha. The body atlas uses 2K for small lettering at arm's length. The detailed inspection file uses 4K.

## Geometry and import

| Visual triangles | LOD 0 | LOD 1 | LOD 2 | LOD 3 |
| --- | ---: | ---: | ---: | ---: |
| [Radio including LCD](Reforger/Radio_F148.fbx) | 6,440 | 2,196 | 684 | 60 |
| [Long antenna](Reforger/Antenna_F148_Whip.fbx) | 348 | 164 | 76 | 12 |
| [Short antenna](Reforger/Antenna_F148_Short.fbx) | 316 | 116 | 52 | 12 |
| **Radio with long antenna** | **6,788** | **2,360** | **760** | **72** |
| Installed `Radio_R148_01.xob` | 6,347 | 2,482 | 780 | 68 |
| Installed `Radio_ANPRC68_01.xob` | 5,383 | 1,865 | 657 | 19 |

The last two rows are counts from local base-game model headers. The R-148 also has a separate two-triangle surface through LOD 2. No game meshes or textures are included. The new model retains moving controls at close range and simplifies them at distance. The receiver uses two visual materials through LOD 2 and one at LOD 3. The antennas reuse the body material.

For re-export, keep the rig, all `Radio_F148*_LOD0` through `_LOD3` meshes and `UBX_Radio_F148` together. The box uses `ItemFireView` and `{D7AE19B4708E0F3D}Common/Materials/Game/Gadgets/gadget_metal.gamemat`. Export each antenna's four meshes separately at the origin. Include custom properties, split normals and triangulation. Disable extra leaf bones and animation baking. See [FBX import](https://community.bistudio.com/wiki/Arma_Reforger:FBX_Import) and [level of detail](https://community.bistudio.com/wiki/Arma_Reforger:Level_Of_Detail).

## Verification boundary

Blender 5.3.1 reopened the packed scenes and reimported all three FBXs with both importers. Checks covered dimensions, triangle counts, UVs, normals, isolated control movement and antenna registration. The side controls and sliders cleared the housing throughout their sampled travel. The front keys use concealed skirts that extend inside the body. Enfusion Blender Tools checked LOD names, density, reduction and material counts.

The files are art sources. Workbench resource compilation, material bindings, LOD transitions in game, attachment prefabs, animation events and live display code remain part of engine integration. Nothing here changes lobby behavior or ships in the Workshop package.
