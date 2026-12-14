# Changelog

One `## x.y.z` section per version, newest first. The section is pasted into the GitHub release for tag `vx.y.z`,
and the release is refused if it's missing.

## 1.0.0
The first public release of Xnounce. Release candidates (`v1.0.0-rc.N`) are published as prereleases while it is
tested.

### Boarding on your cue
- **Boarding starts when you start it**, at the gate, on the first of:
  - the 737 EFB's Airside Services boarding the passengers;
  - loading the aircraft: a payload change on the 737 EFB or the ToLiss ISCS;
  - NO SMOKING (or CHIME) switched off and on **twice within 20 seconds**, with power on.

  The SimBrief boarding time, an open door and the cabin call button no longer start boarding, and the setting
  *Boarding starts* is gone.
- **The doors close on your SimBrief departure time.** Xnounce estimates the loading from the passengers, the fuel
  still to load (SimBrief's ramp fuel against the fuel on board) and the cargo, and the longest of them counts.
  - Everyone aboard early: the cabin waits with the music playing, without more welcomes, and BoardingComplete plays
    10 minutes before the departure time.
  - Running late: boarding goes on until everyone is aboard, the Status tab shows how late, and the pack's
    DepartureDelayed plays 10 minutes after the departure time, if the pack has one.
  - Without a SimBrief plan the doors close when everyone is aboard.
- **Before boarding, the Status tab shows by when to start** ("Start boarding by 19:24Z"), counting the cabin's
  preparation and the loading.
- **Airside Services takes over** a boarding you started another way, and BoardingComplete plays as soon as it
  reports the aircraft loaded (it never played when ATTEND had started the boarding first).
- New settings under Boarding and Timing: the refuelling and cargo rates, the cabin preparation, the double flick's
  window and the DepartureDelayed and Turbulence timings. The per-model boarding times are gone.

### The pilots' signals
- **A NO SMOKING flick** (off and on again within 10 seconds) **gives the routine cues:** after the doors are armed it
  makes the cabin check quick; while taxiing it is the line-up signal; in the climb it tells the crew they may leave
  their seats (AfterTakeoff now); in the cruise it is the top of descent (DescentStarted now, a cabin service that
  hasn't started is dropped); in the descent it is the seats-for-landing signal.
- **The cabin call button** (the ToLiss CALLS panel, ATTEND on the 737) **calls the crew's attention:** during
  boarding it halves the loading time that is left, three presses within 5 seconds complete boarding at once, and
  once everyone is aboard it closes the doors; in the climb and cruise it plays Turbulence (or SeatbeltSignOn if the
  pack has none), at most every 2 minutes; in the descent it makes the cabin check before landing quick. It no longer
  starts boarding, and the line-up and after-takeoff signals moved to the NO SMOKING flick.

### Music and sound
- **The boarding music loops** until boarding is complete; it could stop in the middle of boarding. Tracks up to 60
  minutes play (a 30-minute track was skipped without a word); a track that can't play is named on the Packs tab.
- **New setting Music before boarding** (off): the music plays while the cabin is prepared, from when Airside
  Services starts, or else from when there is power with a door open, and carries on into boarding.
- **Boost quiet audio** replaces *Even loudness*. It is off by default and only raises packs recorded too quietly;
  it never turns a recording down.
- **Worn and Old sound stronger**, and the new setting **PA wear** (70 %) sets how worn the PA sounds, from clean
  to the most worn.
- **Test buttons** beside the PA, music, interphone and buzzer volumes play a few seconds as you would hear them
  where you sit.

### The settings file
- `Output/preferences/Xnounce.ini` now explains every setting in a comment above it (what it does, its values, its
  default), in the order of the Settings pages, so you can change settings before starting X-Plane. Set `reset =
  yes` under `[general]` to start again from the defaults.

### Zibo and LevelUp 737
- **Xnounce now runs on the Zibo 737-800 and the LevelUp 737-600, -700, -800, -900 and -900ER**, with the same
  announcements as on the ToLiss: boarding, the briefings, the cabin's call before takeoff and landing, the flight
  phases from the FMC, landing and deboarding.
- **The cabin's call to the cockpit needs no answer on the 737:** X-Plane's cabin chime sounds once and CabinSecured
  follows on your headset about 2 seconds later, at Xnounce's interphone volume. Cabin calls to the cockpit aren't
  common at US carriers, and the 737's audio panels aren't simulated far enough to take one. On the ToLiss the call
  works as before. The overhead ATTEND button is the cockpit's cabin call, with the same uses as on the ToLiss.
- **Select PA on the audio panel to hear the cabin PA clearly in the cockpit** (the 737 has no PA volume knob; Xnounce's
  PA volume applies). Otherwise you hear it through the cockpit door.
- With an FMC that wasn't set up, Xnounce follows the flight itself.
- **Xnounce follows the EFB's Airside Services** when you use it: boarding starts when the tablet asks for the
  NO SMOKING (or CHIME) switch and you set it, BoardingComplete plays when the aircraft is loaded, and deboarding
  follows the tablet's deboarding. A single cabin call doesn't hurry an Airside boarding.
- New settings page **Zibo / LevelUp**.

### The cabin crew on the 737
- **New, all off by default: the cabin crew can act on the Zibo and LevelUp 737** (Settings → Zibo or LevelUp):
  - **Cabin crew: doors** closes the doors when boarding is complete (stowing the airstairs first) and opens the
    forward left door after the doors are disarmed at the stand, which starts deboarding. It leaves the doors alone
    while the EFB's Airside Services runs the turnaround.
  - **Cabin crew: cabin lights** sets the cabin lights through the flight: white bright by day; at night dimmed for
    takeoff and landing, the **Night cruise lights** preset (Cruise, Night or Sleep) in flight and white medium for
    the cabin service.
  - **Cabin crew: aircraft's chime** (Zibo): the cabin's call to the cockpit sounds the Zibo's own chime.
- **New, on by default: Silence the aircraft's cabin announcements.** The 737's own cabin crew announcements (on the
  LevelUp the safety demo, seatbelts, cabin secure, the 10,000 ft call, taxi-in and the others) are silenced, so they
  no longer play over Xnounce's. The captain's messages still play, and Xnounce waits for them instead of talking
  over them. Switch it off to hear the aircraft's own crew again.
- If you (or another plugin) change a door or the lights, the crew leaves it alone until the next stage of the
  flight. **Run only one automatic cabin-lighting tool:** a plugin that sets the 737's cabin lights by itself presses
  the same buttons you do, so Xnounce can't tell it from you, and the two take turns.
- With Show log on, the Log tab's new **Aircraft check** tries each door, the airstairs, each light setting and the
  chime on the aircraft, with the reading before and after.

### The PA system
- **New setting Settings → Sound → PA system:** Modern (as before), Worn, Old, or Random per airframe. Worn and Old
  play the announcements and the boarding music through an older cabin PA: a small speaker's tinny sound, hiss and
  hum, crackle, and on Old short dropouts and a burst of feedback. Random picks one per tail number, so each aircraft
  keeps its PA. The interphone and the call buzzer stay clean.
- A livery whose pack already sounds old can keep a clean PA with `pa_effects = off` in its `airlinepack.cfg`.
- **New setting Cut out on power transfer** (on): the PA and the music go silent for a moment when the aircraft's
  power moves between ground power, the APU and the engines, as on the real aircraft. The boarding music now
  survives such a short power loss instead of stopping. On the LevelUp the cut-out now also happens (its GPU ↔ APU
  transfers weren't noticed).
- **Without power the PA is silent** whatever that setting says. When the power stays off for 3 seconds, the
  announcement that was playing is dropped and isn't repeated.
- **New setting Cabin acoustics** (on): the PA sounds like a cabin's ceiling speakers instead of a small speaker at
  your ear: fuller, in stereo, with a little room.
- **In the cabin the PA is louder near a row of ceiling speakers** and quieter between rows and towards the galleys
  (Settings → Sound → Ceiling speaker spacing).
- **The cabin is now recognised with camera plugins such as X-Camera.** Announcements no longer sound muffled when
  your view is in the cabin.
- Worn and Old no longer pop: the crackle is soft and rare, the hiss and hum fade in and out, and loud passages are
  rounded off instead of clipped. Starting, stopping and pausing a sound no longer click.

### Fixes from the first 737 flights
- X-Plane's replay no longer resets the flight over and over, and the flight goes on where it was when the replay
  ends.
- **Xnounce sleeps during X-Plane's replay:** the sound pauses and resumes when the replay ends, and nothing is
  decided meanwhile (no SimBrief "en route" / "arrived" lines, no cabin crew actions, no trace rows).
- The SimBrief plan no longer reads "back at" the origin during the takeoff roll.
- The log no longer gets a "boarding plan" line for every passenger who boards.
- An airport X-Plane hasn't loaded yet right after an aircraft load is looked up again for two minutes, instead of
  ignoring the SimBrief plan.
- The log and the Status tab list the announcements the active pack has no file for, so skipped calls are no
  surprise.

### A faster window
- Clicks (Mute, Overwater, Skip, Play now) show at once instead of up to a quarter of a second later, and countdowns
  and the playing position move smoothly.
- The panels are flat and square in the theme's colours instead of black cards.
- With Show log on, the Log tab shows how long the window and its data take per frame.

### Updating with the Skunkcrafts Updater
- **The Skunkcrafts Updater can keep Xnounce up to date** (updater version 4.2.3 or newer), so you no longer need to
  download each version from GitHub. Final releases come on the Main channel, release candidates on the Beta
  channel: pick Beta in the updater's Channel list to test them. Until 1.0.0 is out, Main follows Beta by itself.
  It works from 1.0.0-rc.6: install that one from GitHub, and the updater takes it from there.
- Release candidates and releases now appear on GitHub as soon as they are built.

### FXAnnounce is now Xnounce
- **New name.** The plugin, its folder, its menu, its commands and its files are now called Xnounce.
- **Updating from FXAnnounce:** delete the `FXAnnounce` folder from `X-Plane 12/Resources/plugins/` and copy the
  new `Xnounce` folder in. Your `AirlinePacks` folder stays as it is.
- **Your settings come with you.** The first start reads your old `FXAnnounce.ini` and saves it as
  `Output/preferences/Xnounce.ini`.
- **Your key bindings keep working.** The commands are now `xnounce/...` (`xnounce/window_toggle`, `xnounce/skip`,
  `xnounce/advance`, `xnounce/mute_toggle`, `xnounce/overwater_toggle`, `xnounce/rescan`). The old `fxannounce/...`
  names still work.
- If the old FXAnnounce plugin is still installed, Xnounce stays silent and Status tells you to remove it, so
  announcements never play twice.
- The log is now `Output/Xnounce.log`, and flight traces go to `Output/Xnounce/`.
- Xnounce is made by **Nacelle**. X-Plane's Plugin Admin lists it with the signature `nacelle.xnounce`.

## 0.3.5
A test build on the way to 1.0.0. What plays, and when, is the same as in 0.3.1.
- **Xnounce is made by Nacelle.** The titlebar says so, and X-Plane's Plugin Admin lists the plugin as
  `nacelle.xnounce`.
- **FXAnnounce is now Xnounce.** Delete the old `FXAnnounce` folder from `Resources/plugins/`. Your settings, key
  bindings (`fxannounce/...` still works) and Airline Packs carry over.
- **Zibo and LevelUp 737:** the Zibo 737-800 and the LevelUp 737-600 to -900ER are recognised. Xnounce stays silent on
  them for now; Status says that 737 support is in development.
- The aircraft settings page is named after the loaded aircraft (on a ToLiss it is still *ToLiss*).
- Under the hood, the plugin was restructured so that more aircraft can be added.

## 0.3.1
### Fixes
- **Packs with numbered variants play again.** A pack whose files are only tagged `[1]`, `[2]`, `[3]` (BAW, for
  example) could pick variant 0 for the session. It has no variant 0 files, so the doors, boarding complete, safety
  briefing and after-takeoff announcements were skipped as "no sound in pack". The session variant is now picked at
  random from the variants the pack actually has.
- When the session's variant has no file for an announcement (BAW has ArmDoors `[3]` but no AfterTakeoff `[3]`), the
  untagged file plays as before. If there is none, a file from another variant plays instead of nothing.
- A pack rescan that removes the session's variant picks a new one.
- **Night flights hear the welcome, after-takeoff and after-landing announcements.** When a pack has no file for the
  current time of day (BAW has Morning, Afternoon and Evening, but no Night), the file for the nearest time of day
  plays: at 01:00 the Evening one, at 05:00 the Morning one. A file without a time of day that fits still comes first,
  and the other tags (aircraft, refuelling and so on) still have to match.

## 0.3.0
### A new window
- **Two themes:** *Dark* (night navy with airline blue and red) and *White* (white with airline red). Switch with
  the White / Dark slider in the titlebar.
- **New font:** B612, the font Airbus designed for its cockpit displays.
- **Status** is one page for the flight: a Cabin card (stage, what is playing, boarding progress), a Flight card
  (airline, SimBrief callsign, route with a progress bar, departure and boarding time), the recent and coming
  announcements, and the aircraft, livery and Airline Pack.
- **Timeline** puts what comes next up front, with a countdown or what it is waiting for, and a *Play now* button.
  The history shows Zulu times (hover for local time). Untick *Timeline* in the titlebar to hide the tab.
- **Packs** shows what is playing, with its progress, *Skip* and *Mute*, and the boarding music, above your packs.
  Each file says where it is heard (cabin PA, interphone or music).
- **Settings** is split into pages (Announcements, Sound, Boarding, Timing, ToLiss, Display, Advanced) and changes
  apply at once: no more Apply button. *This flight is overwater* is on the Announcements page.
- Announcements have plain names ("Boarding welcome"); hover to see the Fenix file name.
- **Log** is hidden unless you switch it on (Settings → Advanced → *Show log*). A line that repeats now takes one row
  with a count (x5) instead of filling the view. The live sim inputs, and the "what would play now, and why"
  explanation on the Packs tab, come with it.
- The window can be opened on any aircraft. On one FXAnnounce doesn't support, Status says so and names it, and
  Packs and Settings still work.
- The Inspector tab and its probe checklist are gone; they were for development.
- The text size setting (Settings → Display) is now kept after a restart.

### Departure
- The safety briefing now starts 20–40 s after the aircraft starts moving (pushback, or taxi without a push), not a
  minute after the doors are armed. It used to be half over before the pushback tug was even connected.
- After the briefing and the cabin check, the cabin reports "cabin secured" by interphone during the taxi. The call for
  the crew to take their seats for takeoff (and the cabin dim at night) now waits for you to line up: landing lights
  ON, strobe ON (not AUTO), or a cabin call button once you are taxiing. Without one of those before takeoff thrust,
  it is skipped. A cabin call before you taxi still makes the cabin check quick.
- If you line up early, the cabin hurries its check so the calls still come before takeoff.

### In flight and landing
- After takeoff, a cabin call button, or switching NO SMOKING off and on again within 10 s, tells the crew they may
  leave their seats: the after-takeoff announcement plays straight away.
- Before landing, the cabin reports "cabin secured" once its check is done and you are in the approach phase or below
  10,000 ft. The seats-for-landing call then comes when the gear goes down, or when you flick NO SMOKING, instead of
  at 10,000 ft.
- The after-landing announcement now comes when the spoilers are stowed and the landing lights are off, as intended.
  The spoilers were read wrongly, so it always waited for the 2-minute fallback.

### SimBrief
- After takeoff the Status tab follows your plan ("DLH432 EDDM-LFMN: en route to LFMN, 312 NM", "returning to
  EDDM", "arrived at LFMN") instead of saying the plan is ignored because the departure airport is far away.
- A plan for your next leg can be loaded in flight; it is used once you are at its departure airport.
- The log no longer fills up with "pack locked" lines (thousands per flight) after takeoff.

### After the flight
- New setting Settings → Announcements → **Turnaround**, off by default: the flight is complete after deboarding, and a new
  SimBrief plan from that airport (or a new situation or reload) starts the next one. Switch it on to board the next
  leg at the same gate automatically, as before.

### Boarding
- Boarding no longer ends when the ToLiss doors close by themselves. In AUTO mode ToLiss closes the front door about
  13 minutes after the aircraft loads, which used to trigger "boarding complete" far too early. Boarding now takes a
  realistic time for your passenger count, shown as a countdown in the Status tab. With a SimBrief plan it completes
  about 10 minutes before departure.
- Opening, closing or switching the doors to OPEN in the ISCS no longer changes the boarding. Switching on the
  beacon, pushing back, starting an engine or arming the slides still ends boarding straight away.
- Pressing a cabin call button (FWD, AFT…) during boarding completes it about a minute later.
- If your SimBrief departure time is too close (SimBrief sets the off-block time 30 minutes after you start the
  dispatch unless you change it), boarding is shortened and the Status tab tells you how to fix it.
- If the SimBrief boarding time is more than an hour away, FXAnnounce assumes X-Plane's clock isn't set to your
  flight's time. It boards when the doors open instead and says so in the Status tab. Setting the clock later is
  picked up.
- Without a SimBrief plan, boarding also starts when ToLiss closed the door before you powered up the aircraft.
- After a turnaround, the next boarding starts even if ToLiss closed the door again in the meantime.

### Sound
- The cabin's call to the cockpit now sounds like the A320 cockpit buzzer (a 3-second buzz) instead of a chime.
- Announcements behind the closed cockpit door are now quiet and muffled, as if heard through the door. They get
  clear when you open the door, walk into the cabin or pull the PA knob on the ACP. Settings → Sound has the level,
  the muffle cutoff and a switch to turn muffling off.
- The ACP volume knobs work: the PA knob sets the level of the announcements and the music in the cockpit, and the CAB
  knob sets the level of cabin calls.
- The ACP PA knob is now read from the right place on every ToLiss model. If you never changed it, your settings are
  updated automatically, along with the old, louder closed-door level.

### Fixes
- Loading at a gate with engines running no longer leaves the cabin stuck: boarding is skipped with a note in the
  Status tab, and shutting the engines down at the gate lets you board. The state is now taken 10 s after loading, so
  the aircraft settling in place isn't mistaken for taxiing.
- No more "FMGS not initialized" message after engine shutdown (ToLiss resets the flight phase then).
- Files with names from other announcement tools, such as `BoardingStarted.ogg` or `Turbulence.ogg`, aren't Fenix
  announcements and aren't played. The Packs tab now says so and names the Fenix file name to use instead
  (`BoardingWelcome`, `SeatbeltSignOn`); the log counts them for each pack.
- Log lines no longer show a stray space ("CrewTakeSeats (takeoff) playing").
- The SimBrief plan is no longer written to the log twice when a flight trace starts.

## 0.2.0
### Downloads
- First packaged release: one zip with the plugin for Linux, Windows and macOS (Intel and Apple Silicon), ready to
  copy into `Resources/plugins/`.

### Fixes
- The UI no longer calls into X-Plane while the plugin is unloading (0.1.1). Disabling or reloading FXAnnounce no
  longer risks a crash.
- Your old `boarding_on_call` setting is converted to the new **Boarding starts** setting automatically.

### Changes since 0.1
- ToLiss A320 and A321 support, with boarding timed from the SimBrief plan.
- The A330 and A340 load.
- The Inspector and probe checklist for checking ToLiss values on your own aircraft.
