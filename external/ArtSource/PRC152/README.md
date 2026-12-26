# HARRUS AN/PRC-152(V)2(C)

The model depicts the GPS-equipped handheld from the original U.S. AN/PRC-152 family, with the 15-key front panel, two top selectors, rear GPS antenna and short broadband whip. HARRUS and FALKON III are fictional marks. The serial number is illustrative. The battery, latch and housing share one fixed assembly at every level of detail. There is no battery bone, interior or release animation.

## Open the files

- [H152_PRC152.blend](H152_PRC152.blend) is the detailed assembly. Play frames 1–276 at 30 fps for the 9.2-second inspection. Frame 1 shows the assembled radio. The markers locate the function selector at 32, mode at 58, keypad at 96, preset rocker at 126, volume at 151, PTT at 164, monitor at 179 and whip at 228. Frame 248 exposes the threaded TNC.
- [H152_Reforger.blend](H152_Reforger.blend) opens on the receiver at LOD 0. Unhide H152_Rig and assign H152_Controls_Preview in the Action Editor. Play frames 1–162 at 30 fps. Unlink the action and clear the pose before exporting. The GPS and whip are hidden at the origin for separate export. Use one LOD at a time for inspection.
- [Reforger](Reforger/) contains three rest-pose FBX files. Keep Data beside the FBXs. The packed Blender files open without external textures.

Both files use metres and display millimetres. The base centre is the origin, +Z is up and the inspection model faces −Y. The game source faces +Y. Move Radio in the inspection scene to place the assembly. To pose an individual control, work on a copy, unlink its inspection action at frame 1 and choose its **152 / [part] / Single** action. The blank LCD is a separate surface. No radio logic or readout is active.

## Control rig

The inspection model has 24 meshes, including 20 controls with individual pivots. The game rig has 23 bones, comprising i_root, the controls and two attachment sockets. Translate or rotate the control bones along local Y. Each weighted vertex follows one bone. The animation distances and the mode switch pivot are visual estimates.

| Inspection object | Inspection motion | Game bone |
| --- | --- | --- |
| Key0–Key9, KeyLeft, KeyRight, KeyEnter, KeyClear | +Y, 0.82 mm | i_key_0 through i_key_9, i_key_left, i_key_right, i_key_enter, i_key_clear |
| Preset | X, ±5° | i_preset |
| Volume | Y, ±6° | i_volume |
| PTT | +X, 1.20 mm | i_side_ptt |
| Monitor | +X, 0.85 mm | i_side_monitor |
| Channel | Z, 36° per position from SCAN | i_channel01 |
| Cipher | Z, 45° per position from CT | i_cipher |

The function dial has nine marked positions. The mode lever has three. Both selectors remain movable through LOD 2. The other controls have rigid weights at LODs 0 and 1. The distant key field uses texture detail. All LODs share the same attachment locations.

### Antennas

In the inspection file, hide **Antenna** or **GPS** in collection 04 to see its socket. Hide both and use the **152 / GPS socket** camera to see both connectors. The whip turns and lifts in the demonstration. Its turn count and the concealed connector details are illustrative. The GPS has an independent pivot at its collar.

Align the separate FBXs to the following sockets with no local rotation or translation and unit scale. Keep both unweighted socket bones on import. Their origins are in the game radio's coordinate system.

| File | Socket | Origin in metres | Modelled height above seat |
| --- | --- | --- | ---: |
| [Antenna_H152.fbx](Reforger/Antenna_H152.fbx) | i_antenna | (−0.02170, +0.00725, +0.22935) | 342.90 mm |
| [GPS_H152.fbx](Reforger/GPS_H152.fbx) | i_gps | (−0.02134, −0.02925, +0.21893) | 54.61 mm |

### Geometry and surfaces

| Visual triangles | LOD 0 | LOD 1 | LOD 2 | LOD 3 |
| --- | ---: | ---: | ---: | ---: |
| [Receiver including LCD](Reforger/Radio_H152.fbx) | 4,628 | 1,714 | 210 | 92 |
| Broadband whip | 332 | 156 | 76 | 28 |
| GPS | 156 | 76 | 16 | 8 |
| **Assembled** | **5,116** | **1,946** | **302** | **128** |

The detailed Blender file uses packed 4096² textures. The game materials use the following MatPBRBasic pairs. BCR stores sRGB color in RGB and roughness in alpha. Keep the surface opaque. NMO stores linear DirectX normal XY in red and green, metalness in blue and ambient occlusion in alpha. Bind both maps in Workbench. FBX references the base color map by relative path.

| Surface | BCR | NMO |
| --- | --- | --- |
| Housing, controls and antennas, 2048 × 2048 | H152_BCR.tif | H152_NMO.tif |
| Blank LCD, 512 × 256 | H152_LCD_BCR.tif | H152_LCD_NMO.tif |

Use **H152_LCD** on Radio_H152_LCD_LOD0 through LOD2 for the future display. Each quad has two triangles and uses the entire 0–1 UV rectangle. The visible area measures about 50.8 × 14.7 mm. Match its aspect ratio when drawing text. LOD 3 has a blank glass patch in the body atlas.

Export the receiver group, all receiver and LCD levels, the rig and UBX_Radio_H152 together. The box uses ItemFireView and the gadget_metal game material. Export each antenna's four levels as its own FBX at the origin. Preserve custom properties, split normals, skin weights and triangulation. Disable added leaf bones and animation baking.

## Reference and validation

The [Army C4ISR guide, page 24](https://ordoteststorageaccount.blob.core.windows.net/cohort-website/Radio%20Systems%20Reference%20Guide.pdf#page=24) identifies the RT-1916 family, 12011-2710-01 short broadband antenna and high-capacity pack. The [student guide, pages 21–29](https://studylib.net/doc/26288460/prc-152-manual) describes the GPS version, 13.5-inch whip, keypad and switches. The [Marine Corps training material](https://www.trngcmd.marines.mil/Portals/207/Docs/FMTBE/Student%20Materials/FMST/Block3/FMST%20306%20SO.pdf#page=11) and [museum photograph](https://commons.wikimedia.org/wiki/File:Harris_PRC-152_multiband_radio.agr.jpg) informed control layout, connectors and surface details.

The [manufacturer data sheet](https://tcpremier.l3harris.com/pdf/datasheets/AN-PRC-152.pdf#page=2) lists 2.9 × 9.6 × 2.5 inches including battery and GPS. The model uses this as a nominal envelope. Its casting is 72.82 mm wide, the rear extension brings the depth to 63.48 mm, and the audio cap reaches 243.84 mm. The side buttons, cord and mounted antennas project beyond the housing. The whip tip reaches 572.25 mm above the base.

The [original accessory guide](https://electronicsandbooks.com/edt/manual/Hardware/H/Harris%20www.rfcomm.harris.com/Radio/an-prc-152-Accessories%20c20070710%20%5B8%5D.pdf#page=3) shows a removable GPS antenna. The tall profile follows the side view in [FM 6-02.53](https://www.eastcoastreflector.com/wp-content/uploads/2023/10/TACTICAL-RADIO-OPERATIONS.pdf#page=57). Its height is estimated from that illustration. A [later supply listing](https://www.gsaadvantage.gov/ref_text/47QTCA23D008C/0Z4NUT.3UV0PH_47QTCA23D008C.PDF#page=19) describes a shorter 1.5-inch GPS antenna. The model uses the taller silhouette. The rear plate layout and exact fastener locations are also estimates.

A separate visual review compared the reference photos with renders and checked the LODs. Revisions included switch clearances, the mode label, the cap tether, the grille shading, drum lettering and distant LCD finish. Blender 5.3.1 checks covered moving-part clearances, both FBX importers, socket positions, UVs, normals, skin weights and independent control travel. Enfusion Blender Tools checked LOD naming, density, reduction, materials and collision metadata. These are art sources. Workbench compilation, in-game LOD transitions, attachment prefabs, button events and display simulation are outside this delivery.
