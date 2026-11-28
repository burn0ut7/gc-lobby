# Build a Workshop addon for one GC mission

The dedicated server mounts an addon's declared dependencies as a group. Publishing several missions in a project that declares every terrain and equipment pack makes every scenario inherit those dependencies. Build a separate project per mission to make its saved world determine the package list. Keep the original header and world resource GUIDs so operators can continue using the same launch command.

## Build from the saved mission

Run this on the authoring machine from the GC Lobby checkout. Replace the test project ID and name with the standalone mission's assigned identity for publication. Reuse that identity for future updates. Choose a fresh output directory for each build.

```powershell
python external/source/mission-launcher/build_mission_package.py `
    ../gc-reforger-missions/Missions/Perfk/RaceDayRuha.conf `
    --assets ../gc-reforger-units `
    --stock 'C:/Program Files (x86)/Steam/steamapps/common/Arma Reforger Server/addons' `
    --workshop "$env:USERPROFILE/Documents/My Games/ArmaReforger/addons" `
    --id 7E961126DE100002 --name GCRaceTestMission `
    --require 6566A2D70498DA6B --out "$env:TEMP/RaceDayRuha-review"
```

The final requirement in this example is the bundled Rally DLC. The WCS runtime catalog used on Ruha references its vehicles. Third-party package selection reads the existing retail cache. The builder makes no network calls. The mission checkout and any additional GC source projects need current native resource databases. Supply only GC-owned data projects that may contribute individual resources with `--assets`.

The builder follows the header's world, world layers, nested prefabs, ancestors and GUID-qualified resource strings. It stages referenced GC source assets into `addon/`. An installed third-party resource contributes its owning addon and that addon's declared dependencies. The generated project carries those dependencies. `plan.json` records the source of each direct requirement, all transitive package IDs and alternate providers. The launch server only needs the published addon and its native metadata.

Review the plan for runtime-only behavior. A scripted spawn, a third-party script class embedded directly in a world, or an intentional override of a stock prefab can require an addon without a unique resource reference. Use the native catalog's `m_aRequiredAddonIds` or pass a repeatable `--require` for these. Native header version pins remain in effect. Unresolved resource IDs, ambiguous providers, opaque GC source resources and recognized source-owned script classes stop packaging for review. This tool does not extract script modules. Third-party addons keep their complete declared dependencies.

## Verify and publish

1. Use the launcher's `-Local` mode with the generated `addon/Missions/...conf`, the retail cache as `-AddonDirectory`, a dedicated test profile, and `-StopAfterReceipt`. To measure the mission alone, set `game.mods` to `[]` in the test server JSON. The launcher preserves the production server's explicit baseline mods.
2. Compare the receipt's scenario, world and addon IDs with the plan. Test joining from a client and exercising mission-specific gameplay, including script-selected content. Build and publish the generated project as a separate Workshop addon. Build it in isolation from the original mission and units collections because the extracted resources retain their GUIDs.
3. After the Workshop version is available, register its three native metadata files on the missions repository's `dev` branch under `PublishedMissionPackages/<SCENARIO_GUID>/addon/`: `addon.gproj`, the header at its original `Missions/...conf` path and its adjacent `.conf.meta`. Keep this registration directory outside the original collection's Workshop build. Update the three files together with each published release. The launcher reads them from one commit. Missions without a registration continue using the original project.
4. Launch with the existing GUID-qualified header command. Keep the legacy mission collection and any large collection that pulls it in out of this server's baseline. Loading both versions exposes duplicate resource GUIDs.

## Dedicated server experiment

The clean Race Day Ruha world reached the game server's readiness receipt with seven non-stock addons: the standalone mission, GC Lobby Dev, Ruha, Motorbike, WCS AH-6M, WCS Armaments and AKI Core. The helicopter layers reference the WCS Little Birds. Adding one Big Chungus Rifles AK47 prefab to a disposable copy of the players layer made the same scenario and world load eight. The sole additional ID was `62A711001B8FDEEA`. Both runs used the same retail cache and empty server baseline. A separate Race Day Kunar build reached readiness with five non-stock addons: the mission, Kunar Province, Arma Terrain Core, Motorbike and GC Lobby Dev. These checks cover server startup. Client joins and race completion require playtesting.
