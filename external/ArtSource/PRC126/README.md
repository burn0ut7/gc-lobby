# Magnavex RT-1547 · AN/PRC-126

Open [M126_RT1547.blend](M126_RT1547.blend) in Blender 5.3.1 and press Space. The 11.6-second camera sequence runs at 30 fps. Start at frame 1 for an assembled radio, 85 for the antenna selector, 174 for the rear push-to-talk button, 231 for the battery interface or 301 for the threaded antenna connection.

## Change the equipment

- **Battery** — Select Battery. Use the mesh selector in Object Data Properties to switch between **126 / BA-5588 field case** and **126 / NiCd rechargeable**. Both keep the latch hierarchy and release action. The standard Army battery was a BA-5588/U in a separate case. The opening configuration uses the marked rechargeable pack shown in the paired front and rear scans.
- **Antenna** — The short AS-4094 is in collection 03. To fit the AS-3575, hide Antenna and show both LongAntenna and Tape in collection 04. Set both viewport and render visibility. Use the Long camera to see the entire whip. The tape and gooseneck are separate rigid meshes. The unscrewing demonstration animates the short antenna.
- **Isolated actions** — Select a control in the Outliner and choose its **126 / [control] / Single** action in the Action Editor. Use a working copy to retain the original inspection sequence. For free posing, unlink the inspection action on the selected object at frame 1.

## Motion

The scene uses metres with millimetres displayed. The front faces −Y. The origin is at the base centre. Each moving part has its own local pivot.

| Object | Local motion | Frames |
| --- | --- | --- |
| Radio | Rotates the assembly around Z to show the back | 135–272 |
| Volume | Continuous Z rotation with a marked off position | 29–44 |
| Channel | Ten positions. A −36° step around Z advances 4 to 5 | 47–56 |
| Match | Six positions marked A, B, C, D, E and 50. Rotate about Y by +30° for C to D | 80–89 |
| Set, Incr, Squelch | Individual 0.85 mm presses along +Y | 102–111, 117–126, 128–137 |
| LCD | The UV Warp modifier selects the readout. Material keys drive the backlight | 54, 105, 120, 135 |
| PTT | Rear switch travels 1.15 mm along −Y | 171–186 |
| LatchL, LatchR | Opposing 50° swings around Y | 205–213, 245–254 |
| BailL, BailR | Each strap counter-rotates about its parent spindle | 205–213, 245–254 |
| Battery | Drops 51 mm along −Z after both hooks clear the cross-pins | 215–244 |
| Antenna | Six turns around Z lift the stud 6.35 mm, followed by a straight lift and return | 274–331 |

The LCD sequence illustrates preset change, digit entry and return to the stored value. It uses example frequencies. The graphic animation compresses timing and omits intermediate programming steps.

## Construction

The [Army operator manual, section 1-7](https://w2hx.com/x/PRC-126/063550.pdf#page=16) gives 253.2 × 96.0 × 38.6 mm for the receiver with battery. These are the nominal case dimensions. The lower flange, latch hardware and raised grille extend beyond the main shell. The short configuration reaches 422.05 mm above the base and the long one reaches 1,368.2 mm in the model. Both fit the same socket at (−36, −4.7, 250.6) mm.

The M126 Principled material uses two packed 4096 × 4096 images. BCR stores sRGB base colour and roughness in alpha. NMO stores DirectX normal X and Y, metalness and an unoccluded alpha channel. The shader reconstructs the normal for Blender. A separate packed display texture stores four LCD states. Repeated materials share UV space. The legends, foil, stamped details, wear and finish maps were authored for this model. Magnavex and SART are fictional one-letter substitutions. Serial numbers are illustrative.

## References and limits

- [TM 11-5820-1025-10](https://w2hx.com/x/PRC-126/063550.pdf) covers the field kit, controls, display and mounting sequence. The [maintenance manual](https://radionerds.com/images/1/17/TM_11-5820-1025-24%26P.pdf) identifies the assemblies.
- Brooke Clarke’s [equipment notes](https://www.prc68.com/I/PRC126.shtml), [front](https://www.prc68.com/I/Images/PRC126_51.jpg), [rear](https://www.prc68.com/I/Images/PRC126Bak.jpg), [top](https://www.prc68.com/I/Images/PRC126TB.jpg) and [battery connector](https://www.prc68.com/I/Images/PRC126_J1.jpg) views guided the proportions. Green Radio’s [upper casting](https://www.greenradio.de/bilder2/b_prc126c.jpg) and [assembled example](https://www.greenradio.de/bilder2/b_prc126b.jpg) show the protective ears, side hardware and plain battery case.
- The [short antenna](https://www.prc68.com/I/Images/PRC126Dck.jpg), [gooseneck](https://www.prc68.com/I/Images/PRC126GN.jpg), [tape](https://www.prc68.com/I/Images/PRC126TA.jpg) and [spring clasp](https://www.prc68.com/I/Images/PRC68BatHg.jpg) photographs guided the profiles. [Battery family notes](https://www.prc68.com/I/SRDC.shtml) distinguish the removable battery box and sealed pack.

This is a visual reconstruction. Photo-derived dimensions include control travel, connector seating, spring geometry, casting radii and concealed surfaces. The latches use the same simplified linkage on both packs. The short and long lengths include their mounting studs. Fixed inserts have concealed overlap within their assemblies. There are no internal electronics, cells, flexible antenna simulation or radio communications.

The source has 17 mesh objects including both antenna options, with 310,018 triangles across those objects in the NiCd configuration. A second battery mesh is retained as an alternate data block. Tests covered packed-file readback, open edges, UVs, close-up Cycles renders and 904 moving-pair clearance checks for each battery configuration. This art source stays outside the Workshop build. Game LODs, engine materials and Reforger interaction code remain separate work.
