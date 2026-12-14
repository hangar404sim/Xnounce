# Xnounce
<div align="center">
<img src="docs/header.png" alt="Xnounce: the Xnounce title in B612 beside its window during a boarding" width="100%">

**Automatic cabin announcements for the ToLiss A319, A320 and A321 and the Zibo and LevelUp 737 in X-Plane 12.**

![X-Plane 12](https://img.shields.io/badge/%20-X--Plane%2012-0099D8?style=flat-square&labelColor=1F2328&logo=data:image/svg%2bxml;base64,PHN2ZyB4bWxucz0iaHR0cDovL3d3dy53My5vcmcvMjAwMC9zdmciIHZpZXdCb3g9IjAgMCAyNCAyNCIgZmlsbD0id2hpdGUiPjxwYXRoIGQ9Ik0yMSAxNnYtMmwtOC01VjMuNWExLjUgMS41IDAgMCAwLTMgMHY5bC04IDV2Mmw4LTIuNVYxOWwtMiAxLjVWMjJsMy41LTFMMTUgMjJ2LTEuNUwxMyAxOXYtNS41TDIxIDE2eiIvPjwvc3ZnPg==)
![C++](https://img.shields.io/badge/%20-C++-00599C?style=flat-square&labelColor=1F2328&logo=cplusplus&logoColor=white)
![GPL-3.0](https://img.shields.io/badge/%20-GPL--3.0-A42E2B?style=flat-square&labelColor=1F2328&logo=gnu&logoColor=white)

![Windows](https://img.shields.io/badge/%20-%E2%80%8B-0078D4?style=flat-square&labelColor=1F2328&logo=data:image/svg%2bxml;base64,PHN2ZyB4bWxucz0iaHR0cDovL3d3dy53My5vcmcvMjAwMC9zdmciIHZpZXdCb3g9IjAgMCAyNCAyNCIgZmlsbD0id2hpdGUiPjxwYXRoIGQ9Ik0zIDUuNWw3LjUtMS4xdiA3LjFIM3ptOC41LTEuMkwyMSAzdjguNWgtOS41ek0zIDEyLjVoNy41djcuMUwzIDE4LjV6bTguNSAwSDIxVjIxbC05LjUtMS4zeiIvPjwvc3ZnPg==)
![macOS](https://img.shields.io/badge/%20-%E2%80%8B-A2AAAD?style=flat-square&labelColor=1F2328&logo=apple&logoColor=white)
![Linux](https://img.shields.io/badge/%20-%E2%80%8B-FCC624?style=flat-square&labelColor=1F2328&logo=linux&logoColor=white)

</div>


Xnounce is an automatic purser for X-Plane 12. It plays the cabin announcements of community *Airline Packs* (made
for the Fenix A320 in MSFS, and Universal Announcer packs) at the right moments of the flight, without you pressing
anything: boarding music and welcomes at the gate, the safety briefing, cabin checks, cabin dimming, the
after-takeoff and descent calls, and deboarding.

> [!NOTE]
> The plugin is still being tested in the simulator. If something plays at the wrong time, please include the
> generated log file in a bug report.

<p align="center">
<img src="docs/img/ad-boarding.png" alt="Boarding starts when you do: the Status tab during a boarding" width="49%">
<img src="docs/img/ad-timeline.png" alt="Always one step ahead: the Timeline tab" width="49%">
</p>

## Features
- **Auto selection of Airline Packs**: matches a pack to your livery, SimBrief plan or flight number.
- **Flight tracking**: reads the aircraft's doors, signs, FMS phase, thrust levers, speedbrakes and audio panel to know
  where the flight is, on the ToLiss and on the Zibo and LevelUp 737.
- **Boarding on your cue**: boarding starts when you load the aircraft, when the 737 EFB's Airside Services boards
  the passengers, or when you flick NO SMOKING twice. Xnounce estimates the passengers, the fuel and the cargo still
  to load, and closes the doors on your SimBrief departure time: early, the cabin waits with the music playing; late,
  it tells you how late.
- **Flight phase aware announcements**: follows the Fenix rules to play the right file for the aircraft type, time of
  day, refuelling, flight phase and custom livery tags.
- **Your signals to the cabin**: the NO SMOKING flick gives the routine cues (cabin check, line-up, crew may leave
  their seats, top of descent, seats for landing); the cabin call button calls the crew's attention (turbulence, a
  quicker boarding).
- **Spatial audio**: PA announcements are muffled behind a closed cockpit door and clear up when you open it, move to
  the cabin or listen on the PA. An older airframe can have a worn PA. Every volume has a Test button.
- **Interactive cabin calls**: the cabin calls the cockpit and waits for you to answer on the ToLiss (on the 737 the
  message plays without an answer).
- **Cabin crew on the 737** (each action off until you switch it on): doors and cabin lights.
- **Pause sync**: audio pauses and resumes with the simulator.

<p align="center">
<img src="docs/img/ad-packs.png" alt="Your packs, the right file: the Packs tab" width="49%">
<img src="docs/img/ad-sound.png" alt="Heard from the right seat: the Sound settings with their Test buttons" width="49%">
</p>

## Requirements
**Needed**
- X-Plane 12 (the window uses Panel Graphics on X-Plane **12.4.4-R1** and later, with an OpenGL fallback on older versions (NOT TESTED)).
- The ToLiss A319, A320 or A321 (CEO or NEO). ToLiss A320 NEO 1.3 and A321 CEO 1.8 or later are recommended.
- Or the Zibo 737-800, or a LevelUp 737 (-600, -700, -800, -900, -900ER).
- Airline Packs in the Fenix format, or Universal Announcer packs. They are third-party content and **not
  included**. Put them in `X-Plane 12/Resources/plugins/AirlinePacks/`.

> [!TIP] 
> Use Announcement Hangar (Cabin Announcements For Fenix) to find and download Airline Packs for this plugin. This is a discord server that hosts Airline Packs for the Fenix A320 in MSFS. The packs are free to download.

**Optional**
- [simbrief_hub](https://github.com/hotbso/simbrief_hub) with your SimBrief Pilot ID. It supplies the plan
  (departure time, airline, flight number, passengers, fuel and freight). Xnounce doesn't download anything itself.

## Install
1. Download the latest `Xnounce-x.y.z.zip` from the [Releases page](https://github.com/nacelle-sim/Xnounce/releases)
   and extract it. One zip works on Linux, Windows and macOS (Intel and Apple Silicon).
2. Copy both folders, `Xnounce` and `AirlinePacks`, into `X-Plane 12/Resources/plugins/`. If you already have an
   `AirlinePacks` folder, let them merge: nothing of yours is replaced.
3. Put your Airline Packs into `X-Plane 12/Resources/plugins/AirlinePacks/`. Each pack is a folder named with the
   airline's ICAO code (`DLH`, `BAW`…), plus an optional `Default` folder.
4. Start X-Plane and load a ToLiss A319, A320 or A321, or a Zibo or LevelUp 737. If you add packs later, use the
   `xnounce/rescan` command.
5. Xnounce stays dormant on every other aircraft. The A330 and A340 are planned for a later version.

**Updating:** replace the `Xnounce` folder. Settings are kept.

**Updating with the [Skunkcrafts Updater](https://updater.skunkcrafts.com/)** (version 4.2.3 or newer): once
Xnounce 1.0.0-rc.6 or newer is installed, the updater lists it and keeps it up to date. Final releases come on the
Main channel. Release candidates come on the Beta channel: pick Beta in the updater's Channel list to test them, and
Main to go back. Until 1.0.0 is out, Main follows Beta by itself.

**Coming from FXAnnounce (0.3.1 or older)?** Xnounce is the same plugin under its new name. Delete the old
`FXAnnounce` folder from `Resources/plugins/` and copy `Xnounce` in. Your settings are carried over on the first
start, and key bindings to the old `fxannounce/...` commands keep working.

**macOS:** the plugin isn't notarized by Apple. If X-Plane reports that Xnounce can't be opened or verified, run
this once in Terminal (adjust the path to your X-Plane folder), then restart X-Plane:
```
xattr -dr com.apple.quarantine "/Applications/X-Plane 12/Resources/plugins/Xnounce"
```

## Choosing a pack for a livery
In this order, the plugin goes:
1. **Per-livery file:** `airlinepack.cfg` in the livery folder:
   ```
   airline = BAW
   custom_tags = WiFi,USB
   overwater = no
   ```
2. **Central mapping:** `AirlinePacks/liveries.ini`, keyed by a pattern on the livery folder name:
   ```
   [British Airways*]
   airline = BAW
   ```
3. **SimBrief plan:** its callsign (such as `BAW123`), when the plan starts at this airport.
4. **Flight number** entered in the MCDU (`BAW123` or `BA123`).
5. **Livery folder name:** for example "Lufthansa (D-AIJB)" → DLH.
6. **`Default`** pack, if you have one.

Sounds from different packs are never mixed.

## Using it
- **Window:** Plugins → Xnounce → Show/hide window, or bind the `xnounce/window_toggle` command. It works on
  any aircraft; on one Xnounce doesn't support, Status says so.
  - **Status:** the cabin (stage, what plays now, what comes next), your SimBrief flight, and the aircraft, livery
    and Airline Pack.
  - **Timeline:** what comes next and the history of the flight. Untick *Timeline* in the titlebar to hide it.
  - **Packs:** what is playing (with Skip and Mute), the active pack, and every installed pack and file.
  - **Settings:** pages for announcements, sound, boarding, timing, your aircraft (named after it, for example
    *ToLiss*), display and advanced options. Changes apply at once.
  - **Log:** switch it on in Settings → Advanced → *Show log*. It also shows the live sim inputs and, on the Packs
    tab, an explanation of what would play now and why.
  - The *White / Dark* switch in the titlebar picks the theme.
- **Commands** (bind them in X-Plane's keyboard settings):
  - `xnounce/skip`: stop the current announcement.
  - `xnounce/advance`: fire the next event now.
  - `xnounce/mute_toggle`.
  - `xnounce/overwater_toggle`: enable `[Overwater]` announcements for this flight.
  - `xnounce/rescan`: look for new packs and files.
- **Boarding** starts when you start it, at the gate:
  - on the 737 with the EFB's **Airside Services**, Xnounce follows them: boarding starts when they board the
    passengers, and is complete as soon as they report the aircraft loaded;
  - otherwise when you **load the aircraft**: a payload change on the 737 EFB or the ToLiss ISCS;
  - or when you flick **NO SMOKING** (CHIME on some 737s) off and on **twice within 20 s**, with power on.

  An open door or a cabin call doesn't start it. With a SimBrief plan the Status tab tells you by when to start
  ("Start boarding by 19:24Z").
- **Boarding complete:** Xnounce estimates the loading: the passengers, the fuel still to load (SimBrief's ramp fuel
  against what is on board) and the cargo; the longest of them counts. The doors close when everything is aboard,
  but not before 10 min before the SimBrief departure time:
  - done early, the cabin waits with the music playing ("Everyone aboard, doors close 20:55Z");
  - done late, the Status tab shows the delay, and 10 min after the departure time the pack's DepartureDelayed
    plays, if it has one.

  The beacon, pushback or an engine start end boarding sooner. The ToLiss doors don't: in AUTO they close on their
  own timer. If X-Plane's clock is more than 3 h from your departure time, Xnounce assumes it isn't set to your
  flight's time and closes the doors when the aircraft is loaded.
- **Boarding music** loops until boarding is complete. Settings → Boarding → **Music before boarding** plays it
  while the cabin is prepared, before boarding starts.
- **Your signals to the cabin:** the cabin call button (FWD, AFT, ALL… on the ToLiss overhead CALLS panel, ATTEND on
  the 737) and a NO SMOKING flick (off and on again within 10 s):

  | When | Cabin call | NO SMOKING flick |
  |---|---|---|
  | At the gate, before boarding | nothing | twice within 20 s: boarding starts |
  | During boarding | the loading time is halved; three calls within 5 s: boarding complete now | nothing |
  | Everyone aboard, waiting | the doors close now | nothing |
  | Doors armed, before taxiing | nothing | the cabin check is quick |
  | Taxiing | nothing | line-up: crew take seats (also landing lights or strobe ON) |
  | Climb, before the after-takeoff call | turbulence | crew may leave their seats: after-takeoff call now |
  | Cruise | turbulence, at most every 2 min | top of descent: the descent call now |
  | Descent | the cabin check is quick | seats for landing (also the gear down) |

  The turbulence call plays the pack's Turbulence, or SeatbeltSignOn if it has none.
- **Departure:** the safety briefing starts 20–40 s after the aircraft starts moving (pushback, or taxi without a push).
  When the cabin check is done, the cabin reports "cabin secured" by interphone during the taxi. The call to take seats
  for takeoff, and the cabin dim at night, wait for your line-up signal. Without one before takeoff thrust, the seats
  call is skipped.
- **SimBrief in flight:** after takeoff the Status tab follows the plan ("en route to LFMN, 312 NM", "returning to
  EDDM", "arrived at LFMN"). An OFP for your next leg can be loaded at any time; it is used once you are at its
  departure airport.
- **After the flight:** with Settings → Announcements → **Turnaround** off (the default), the flight is complete after
  deboarding. A new SimBrief plan from that airport, a new situation or a reload starts the next one. With Turnaround
  on, the next leg's boarding starts at the same gate on the same cues as the first.
- **Loaded with engines running?** Boarding is skipped. Shut the engines down at the gate to board.
- **Settings file:** `Output/preferences/Xnounce.ini`. Every setting has a comment above it (what it does, its values,
  its default), so you can change settings in a text editor before starting X-Plane. Set `reset = yes` under
  `[general]` to start again from the defaults.
- **Sound:** Settings → Sound has a **Test** button beside the PA, music, interphone and buzzer volumes: it plays a
  few seconds as you would hear it where you sit. **PA system** picks a Modern, Worn or Old cabin PA (or one per
  airframe), **PA wear** how worn it sounds, and **Boost quiet audio** raises packs recorded too quietly.
- **Log:** `Output/Xnounce.log`. Turn on **Record flight trace** to also write a CSV trace to `Output/Xnounce/`.
  Traces can contain your SimBrief or account details, so check them before you share them.

## What's new
See [CHANGELOG.md](CHANGELOG.md) for the changes in each version.

## Known limitations
- **Fenix names only.** Files must use Fenix announcement types: BoardingWelcome, BoardingComplete, ArmDoors,
  DisarmDoors, PreSafetyBriefing, SafetyBriefing, CrewTakeSeats, CabinDim, CabinSecured, AfterTakeoff, SeatbeltSignOn,
  SeatbeltSignOff, CabinService, DescentStarted, AfterLanding, DeboardingStarted, DeboardingComplete, Decompression
  and BoardingMusic. The Fenix legacy names also work: CrewSeatsTakeoff/Landing, CabinDimTakeoff/Landing,
  CallCabinSecureTakeoff/Landing, DescentSeatbelt(s), FastenSeatbelt and DisembarkStarted. Of the Universal
  Announcer types, Turbulence and DepartureDelayed play too. Other names (BoardingStarted…) are listed in the Packs
  tab with the Fenix name to rename them to, and are not played.
- **Phase estimate without an FMS.** If the FMGS or FMC isn't initialized, Xnounce estimates the flight phase from
  the aircraft's state. Short flights still get the main calls, but timing is less precise.
- **Overwater** is set per flight from the livery config, Settings → Announcements or the command, not from the route.
- **Changes to the aircraft only when you ask.** On the ToLiss, Xnounce only reads. On the 737, the cabin crew's
  doors and lights act on the aircraft only when you switch them on; silencing the 737's own crew announcements (on
  by default) only mutes sounds.
- **A330 and A340** are not supported yet.

## Build from source
```
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```
The plugin is written to `build/dev/Xnounce/<platform>/Xnounce.xpl`. Releases are built, tagged and published by CI
when a new version reaches `main` (`docs/ARCHITECTURE.md` § 6). Developers: start with `docs/DEVELOPING.md`. `docs/` also has the behaviour
spec (`VP_SPEC.md`), the design (`ARCHITECTURE.md`), one document per aircraft (`aircraft/`), how to add an
aircraft (`ADDING_AN_AIRCRAFT.md`) and the in-sim checklist (`ACCEPTANCE.md`). The pictures in this README are drawn
from the window's own code, not taken in the simulator: `xn_shots` renders every tab (configure with
`-DXN_SHOTS=ON`), and `tools/readme_art/render.sh` lays them out.

## Credits
- **Fenix Simulations:** the Airline Packs format and the cabin announcement rules that Xnounce follows. Xnounce
  is not affiliated with Fenix.
- **Universal Announcer:** the pack format and announcement types that Xnounce also reads. Xnounce is not affiliated
  with Universal Announcer.
- **ToLiss:** the A319, A320 and A321 for X-Plane.
- **Zibo (the 737-800 modified) and LevelUp (the 737NG series):** the 737s for X-Plane.
- **simbrief_hub by hotbso:** the SimBrief plan interface.
- **B612** and **B612 Mono** by Airbus and Intactile Design, under the SIL Open Font License 1.1
  (`licenses/B612-OFL.txt`).
- **Dear ImGui, ImgWindow, libogg, libvorbis, doctest** and the **X-Plane SDK** (Laminar Research).
- Thanks to the Airline Pack makers for their packs.

## Agentic Coding Disclaimer
This project was developed with the assistance of Claude, an AI language model by Anthropic. 

What did Claude do? Pulled Toliss datarefs from the SDK, developed most of the code alongside a human developer, and integrated with X-Plane 12 imGUI and plugin development. Human oversight was provided throughout the development process, including code review, testing, and final decision making.

## License
Xnounce is made by Nacelle and licensed under the GNU General Public License v3.0 (see `LICENSE`).
Airline Packs and the ToLiss, Zibo and LevelUp aircraft are third-party content and are not included or covered by
this license. Xnounce is not affiliated with Laminar Research, ToLiss, the Zibo or LevelUp teams, or Fenix
Simulations.
