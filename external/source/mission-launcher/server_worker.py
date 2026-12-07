"""Single-owner dedicated server worker. Python standard library only.

The supervisor retains a live child handle; it never kills a process by saved PID.
After a supervisor crash, an ambiguous launch requires operator reconciliation.
"""
from __future__ import annotations

import argparse
import getpass
import json
import os
from pathlib import Path
import subprocess
import time
import urllib.error
import urllib.parse
import urllib.request
import uuid

from mission_launch import VANILLA, digest, guid, reference
from server_plan import make_plan, project_version, projects


def read(path):
    return json.loads(Path(path).read_text(encoding="utf-8-sig"))


def event_briefing_id(assignment):
    binding = assignment.get("manifest", {}).get("briefingLaunchId")
    if binding is None:
        return None
    if uuid.UUID(binding) != uuid.UUID(assignment["requestId"]):
        raise ValueError("Briefing launch ID does not match this assignment")
    return str(uuid.UUID(binding))


def save(path, value):
    temporary = path.with_suffix(".tmp")
    with temporary.open("w", encoding="utf-8") as stream:
        json.dump(value, stream, indent=2)
        stream.flush()
        os.fsync(stream.fileno())
    os.replace(temporary, path)


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        raise ValueError("Launch API redirects are not allowed")


class Api:
    def __init__(self, url, key):
        parsed = urllib.parse.urlsplit(url)
        if parsed.username or parsed.password or parsed.query or parsed.fragment:
            raise ValueError("Invalid launch API URL")
        if parsed.scheme != "https" and not (parsed.scheme == "http" and parsed.hostname in {"127.0.0.1", "localhost", "::1"}):
            raise ValueError("Launch API requires HTTPS except on localhost")
        if not key:
            raise ValueError("Server credential is missing")
        self.url, self.key = url.rstrip("/"), key
        self.opener = urllib.request.build_opener(NoRedirect)

    def post(self, path, value):
        request = urllib.request.Request(self.url + path, data=json.dumps(value).encode(),
                                         headers={"Authorization": "Bearer " + self.key, "Content-Type": "application/json"})
        with self.opener.open(request, timeout=15) as response:
            if response.status == 204:
                return None
            data = response.read(16 * 1024 * 1024 + 1)
            if len(data) > 16 * 1024 * 1024:
                raise ValueError("Launch API response exceeds limit")
            return json.loads(data)


def receipt_matches(receipt, plan, nonce):
    if receipt.get("version") != 1 or receipt.get("launchId") != nonce:
        return False
    identity = lambda value: reference(value)[0] if value.startswith("{") else guid(value)
    if identity(receipt["scenario"]) != reference(plan["scenario"])[0]:
        raise ValueError("Server loaded another scenario")
    if identity(receipt["world"]) != reference(plan["world"])[0]:
        raise ValueError("Server loaded another world")
    if receipt["worldFile"].replace("\\", "/").casefold() != plan["worldFile"].replace("\\", "/").casefold():
        raise ValueError("Actual loaded world does not match the requested world")
    actual = {x.upper() for x in receipt["addonGuids"]} - VANILLA
    expected = {x["modId"] for x in plan["mods"]}
    if actual != expected:
        raise ValueError(f"Loaded addon mismatch: missing={sorted(expected-actual)}, extra={sorted(actual-expected)}")
    return True


def arguments(plan, executable, run, nonce, local_base_project=None):
    """Private fresh profile and isolated local search directory; no shell launch."""
    config = run / "server.json"
    profile = run / "profile"
    profile.mkdir()
    save(config, plan["config"])
    args = [str(Path(executable).resolve()), "-profile", str(profile),
            "-gcLaunchId", nonce, "-noSplash", "-maxFPS", "60"]
    if plan["mode"] == "local":
        if plan["config"].get("bindPort", 2001) != 2001:
            raise ValueError("Local diagnostic launch uses the engine's RPL port 2001; JSON server settings require Workshop mode")
        if local_base_project:
            args.extend(["-gproj", str(Path(local_base_project).resolve())])
        stage = run / "addons"
        stage.mkdir()
        for mod in plan["mods"]:
            project = Path(mod["project"])
            if digest(project) != mod["projectSha256"]:
                raise ValueError("Installed project changed after planning")
            expected = plan.get("requiredAddonVersions", {}).get(mod["modId"])
            if expected and project_version(project, mod["modId"]) != expected:
                raise ValueError(f"Installed addon version changed after planning: {mod['modId']}")
            target = stage / mod["id"]
            if os.name == "nt":
                import _winapi
                _winapi.CreateJunction(str(project.parent), str(target))
            else:
                target.symlink_to(project.parent, target_is_directory=True)
        args.extend(["-addonsDir", str(stage), "-addons", ",".join(x["id"] for x in plan["mods"])])
        args.extend(["-server", plan["scenario"]])
    else:
        # Reforger checks and updates the worker's shared Workshop cache at startup.
        args.extend(["-config", str(config), "-addonDownloadDir", str(run.parent / "workshop")])
    return args, profile


class Worker:
    def __init__(self, settings, api):
        self.settings, self.api = settings, api
        self.directory = Path(settings["stateDirectory"]).resolve()
        self.directory.mkdir(parents=True, exist_ok=True)
        self.state_path = self.directory / "state.json"
        self.child = None
        self.output = None
        self.launcher_run = None
        self.state = read(self.state_path) if self.state_path.exists() else {}
        if self.state.get("phase") in {"starting", "serving"}:
            raise ValueError("Previous server ownership is uncertain; reconcile its process and archive state.json before restarting")

    def persist(self):
        save(self.state_path, self.state)

    def stop_child(self):
        if self.child is not None:
            if self.launcher_run and self.child.poll() is None:
                (self.launcher_run / "stop").touch()
                self.child.wait(timeout=60)
            if self.child.poll() is None:
                self.child.terminate()
                try:
                    self.child.wait(timeout=20)
                except subprocess.TimeoutExpired:
                    self.child.kill()
                    self.child.wait(timeout=10)
            self.child = None
            self.launcher_run = None
        if self.output:
            self.output.close()
            self.output = None

    def launch_managed(self, assignment):
        settings = self.settings["startMission"]
        manifest = assignment["manifest"]
        scenario = manifest["scenario"]
        reference(scenario)
        profile = settings.get("missions", {}).get(assignment["missionId"], {})
        if not profile and manifest["source"]["repository"].lower() != "global-conflicts-arma/gc-reforger-missions":
            raise ValueError("This catalogue source requires a configured mission profile")
        run = self.directory / str(uuid.uuid4())
        run.mkdir()
        required = [guid(x) for x in manifest["requiredAddonIds"] + profile.get("requiredAddonIds", [])]
        job = {"scenario": scenario, "requiredAddonIds": required,
               "world": manifest.get("metadata", {}).get("world")}
        binding = event_briefing_id(assignment)
        if binding:
            job["briefingLaunchId"] = binding
        save(run / "assignment.json", job)
        timeout = int(settings.get("startupTimeoutSeconds", 600))
        if not 1 <= timeout <= 86400:
            raise ValueError("Invalid mission startup timeout")
        args = ["powershell.exe", "-NoProfile", "-File", str(Path(__file__).with_name("Start-GCMission.ps1")),
                "-Mission", profile.get("header", scenario), "-Config", profile.get("config", settings["config"]),
                "-ServerExe", self.settings["executable"], "-ProfileDirectory", settings["profileDirectory"],
                "-AddonDownloadDirectory", settings["addonDownloadDirectory"], "-WorkerDirectory", str(run),
                "-StartupTimeoutSeconds", str(timeout)]
        if settings.get("dedicatedService"):
            args.extend(["-DedicatedService", settings["dedicatedService"]])
        if profile.get("native"):
            if not Path(profile["header"]).is_absolute():
                raise ValueError("Native missions require a privately configured absolute header path")
            args.append("-NativeScenario")
        if settings.get("local"):
            args.append("-Local")
            if "localBaseProject" in settings:
                args.extend(["-LocalBaseProject", settings["localBaseProject"]])
            if "addonDirectory" in settings:
                args.extend(["-AddonDirectory", settings["addonDirectory"]])
        def report(stage):
            try:
                self.api.post(f"/api/v1/catalog/launch-worker/{assignment['requestId']}/progress",
                              {"claimId": assignment["claimId"], "stage": stage})
            except (urllib.error.URLError, TimeoutError):
                print(f"Could not report {stage}; continuing launch.", flush=True)

        def wait_for(name, child):
            deadline = time.monotonic() + timeout
            while not (run / name).exists():
                if child.poll() is not None:
                    raise ValueError("Mission launcher exited. Inspect " + str(run / "launcher.log"))
                if time.monotonic() >= deadline or (self.directory / "stop.txt").exists():
                    raise ValueError("Mission launcher stopped or timed out")
                time.sleep(0.25)
        excluded = {"PSMODULEPATH", self.settings.get("credentialEnvironment", "").upper()}
        environment = {k: v for k, v in os.environ.items() if k.upper() not in excluded}
        if os.name == "nt" and not profile and not settings.get("local"):
            # Only fixed arguments cross cmd.exe. The selected header and private
            # server paths are data passed to the bundled PowerShell launcher.
            parameters = {"Mission": scenario, "Config": str(GC_CONFIG), "ServerExe": self.settings["executable"],
                          "ProfileDirectory": settings["profileDirectory"], "AddonDownloadDirectory": settings["addonDownloadDirectory"],
                          "WorkerDirectory": str(run), "StartupTimeoutSeconds": timeout}
            if settings.get("dedicatedService"):
                parameters["DedicatedService"] = settings["dedicatedService"]
            job = run / "parameters.json"
            save(job, parameters)
            environment["GC_LOBBY_JOB"] = str(job)
            launcher_directory = Path(settings.get("launcherDirectory", Path(__file__).resolve().parents[2]))
            launcher = launcher_directory / "Start-GCMission.bat"
            if not launcher.is_file():
                raise FileNotFoundError(f"Missing GC mission launcher: {launcher}")
            shell = Path(os.environ["SystemRoot"]) / "System32" / "cmd.exe"
            pending = subprocess.Popen([str(shell), "/d", "/c", r".\Start-GCMission.bat", "--website-launch"],
                                       cwd=launcher_directory, env=environment, creationflags=subprocess.CREATE_NEW_CONSOLE)
        else:
            with (run / "launcher.log").open("wb") as output:
                pending = subprocess.Popen(args, env=environment, stdout=output, stderr=subprocess.STDOUT,
                                           creationflags=subprocess.CREATE_NO_WINDOW if os.name == "nt" else 0)
        try:
            wait_for("plan.json", pending)
            plan_hash = digest(run / "plan.json")
            report("planReady")
            self.stop_child()
            self.state.update(phase="starting", run=str(run))
            self.persist()
            self.child, self.launcher_run = pending, run
            (run / "start").touch()
            report("startupRequested")
            wait_for("ready.json", pending)
            ready = read(run / "ready.json")
            if ready["scenario"].casefold() != scenario.casefold() or pending.poll() is not None:
                raise ValueError("Mission launcher readiness mismatch")
            return plan_hash, ready["processId"]
        except BaseException:
            (run / "stop").touch()
            if self.child is pending:
                self.stop_child()
            # Before handoff the pending launcher cannot start the game.
            elif not (run / "start").exists():
                if pending.poll() is None:
                    pending.terminate()
                pending.wait()
            raise

    def step(self):
        if self.state.get("result"):
            self.api.post(f"/api/v1/catalog/launch-worker/{self.state['assignment']['requestId']}/result", self.state["result"])
            self.state = {"phase": "serving" if self.child and self.child.poll() is None else "idle"}
            self.persist()
            return
        if "claimId" not in self.state:
            self.state["claimId"] = str(uuid.uuid4())
            self.persist()
        assignment = self.api.post("/api/v1/catalog/launch-worker/claim", {"claimId": self.state["claimId"]})
        if assignment is None:
            return
        if assignment["claimId"] != self.state["claimId"]:
            raise ValueError("Queue returned another claim")
        if assignment["status"] != "running":
            # Lost acknowledgement after a terminal result; never execute it again.
            self.state = {"phase": "serving" if self.child and self.child.poll() is None else "idle"}
            self.persist()
            return
        self.state["assignment"] = assignment
        self.persist()
        plan = None
        pid = None
        try:
            if self.settings.get("startMission"):
                plan_hash, pid = self.launch_managed(assignment)
                plan = {"planSha256": plan_hash}
                status, summary = "completed", "Mission launcher confirmed server startup"
            else:
                deployment = self.settings["deployments"][assignment["missionId"]]
                plan = make_plan(assignment, deployment, projects(self.settings["projects"]),
                                 self.settings["coreAddonIds"], self.settings["serverTemplate"], self.settings["mode"])
                run = self.directory / str(uuid.uuid4())
                run.mkdir()
                nonce = str(uuid.uuid4())
                args, profile = arguments(plan, self.settings["executable"], run, nonce, self.settings.get("localBaseProject"))
                binding = event_briefing_id(assignment)
                if binding:
                    website = read(self.settings["lobbyProfileConfig"])["website"]
                    private = profile / "profile"
                    private.mkdir(exist_ok=True)
                    save(private / "GCLobby.json", {"website": website})
                    args.extend(["-gcBriefingLaunchId", binding])
                save(run / "plan.json", plan)
                self.stop_child()
                self.state.update(phase="starting", run=str(run), nonce=nonce)
                self.persist()  # Crash from this point must not trigger an automatic duplicate launch.
                self.output = (run / "launcher.log").open("wb")
                self.child = subprocess.Popen(args, cwd=str(Path(args[0]).parent), stdout=self.output, stderr=subprocess.STDOUT,
                                              creationflags=subprocess.CREATE_NO_WINDOW if os.name == "nt" else 0)
                pid = self.child.pid
                self.state["processId"] = pid
                self.persist()
                deadline = time.monotonic() + self.settings.get("startupTimeoutSeconds", 180)
                ready = False
                while time.monotonic() < deadline:
                    if (self.directory / "stop.txt").exists():
                        raise ValueError("Worker shutdown requested during startup")
                    if self.child.poll() is not None:
                        raise ValueError(f"Server exited during startup ({self.child.returncode})")
                    receipt_path = profile / "profile" / "GCLaunchReceipt.json"
                    if receipt_path.exists():
                        try:
                            receipt = read(receipt_path)
                        except (json.JSONDecodeError, OSError):
                            time.sleep(0.5)  # Writer may still be closing its receipt.
                            continue
                        if receipt_matches(receipt, plan, nonce):
                            ready = True
                            break
                    time.sleep(0.5)
                if not ready:
                    raise ValueError("Server did not acknowledge the requested mission before startup timeout")
                status, summary = "completed", "Dedicated server confirmed scenario, world and exact addon set"
            self.state["phase"] = "serving"
        except (ValueError, OSError, KeyError, TypeError) as error:
            # Preserve an existing server when planning fails; stop only a new failed launch.
            if self.state.get("phase") == "starting":
                self.stop_child()
            status, summary = "failed", str(error)[:1900]
            self.state["phase"] = "serving" if self.child and self.child.poll() is None else "idle"
        self.state["result"] = {"claimId": self.state["claimId"], "status": status,
                                "summary": " ".join(summary.split()),
                                "planSha256": plan["planSha256"] if plan else "", "processId": pid}
        self.persist()
        print(status + ": " + summary, flush=True)


GC_SERVER = Path(r"C:\steamCMD\steamapps\common\Arma Reforger Server")
GC_CONFIG = GC_SERVER / "configs" / "new-modpack.json"


def lobby_settings():
    profile = Path(r"C:\Users\Administrator\Documents\My Games\ArmaReforger")
    return {"apiUrl": "https://new.globalconflicts.net", "credentialEnvironment": "GC_MISSION_LAUNCH_KEY",
            "stateDirectory": r"C:\GC\private\mission-launch-state",
            "executable": str(GC_SERVER / "ArmaReforgerServer.exe"),
            "startMission": {"launcherDirectory": r"C:\ArmAServers\scripts\reforger",
                             "config": str(GC_CONFIG), "profileDirectory": str(profile),
                             "addonDownloadDirectory": str(profile)}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--settings", type=Path)
    mode.add_argument("--gc-lobby", action="store_true")
    args = parser.parse_args()
    settings = lobby_settings() if args.gc_lobby else read(args.settings)
    credential = os.environ.get(settings["credentialEnvironment"], "")
    if args.gc_lobby:
        for path in [GC_CONFIG, Path(settings["executable"])]:
            if not path.is_file():
                parser.error(f"Missing GC Lobby server file: {path}")
        if not credential:
            credential = getpass.getpass("Website mission launch key: ")
        print(f"Listening for GC Lobby missions using {GC_CONFIG}", flush=True)
    directory = Path(settings["stateDirectory"]).resolve()
    directory.mkdir(parents=True, exist_ok=True)
    # OS lock releases on process exit; a stale filename is not a live owner.
    lock = (directory / "worker.lock").open("a+b")
    lock.seek(0)
    if os.name == "nt":
        import msvcrt
        msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
    else:
        import fcntl
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
    worker = Worker(settings, Api(settings["apiUrl"], credential))
    try:
        while not (directory / "stop.txt").exists():
            try:
                worker.step()
            except (urllib.error.URLError, TimeoutError) as error:
                print("Launch API unavailable; retaining the same claim: " + type(error).__name__, flush=True)
            time.sleep(settings.get("pollSeconds", 3))
    finally:
        worker.stop_child()
        if worker.state.get("phase") in {"starting", "serving"}:
            # Keep any unreported outcome/claim for recovery, but no child survives clean shutdown.
            worker.state["phase"] = "idle"
            worker.persist()
        lock.close()


if __name__ == "__main__":
    main()
