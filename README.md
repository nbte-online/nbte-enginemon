# EngineMon — engine and car values on the iDrive screen ("Engine Monitor")

![Engine Monitor's list in the emulator: Open full screen, Record a log, the values, and the rpm panel](screenshot.png)

Ukrainian: [README.uk.md](README.uk.md)

Engine Monitor has two looks with the same functions, and it opens in the one you used last.

**The iDrive list** is the default. On the left, an ordinary iDrive list: *Open full screen*, *Record a log*, then
engine speed, temperatures, torque, consumption, road speed, gear, battery, outside temperature, fuel and engine
status, updated twice a second. On the right, the screen's 540×540 panel: an rpm dial with the gear in the middle,
road speed, coolant and fuel, drawn by the small program `enginemon-panel`.

**The full screen** opens from the first row of the list. The HMI keeps its own title bar (home, "Engine Monitor", the
clock); below it the program `enginemon-view` draws four pages, and the controller's wheel turns them: **Drive** (rpm
dial with the gear, road speed, coolant, oil, fuel and range), **Engine** (coolant, oil, outside, battery, torque,
consumption), **Record a log** (press to go into it) and **iDrive list** (press to return to the list). Back leaves
the app. A popup or a notification hides the full screen at once and the HMI shows it as usual; then it comes back.

![The full screen, page Drive](dashboard.png)

![The full screen, page Engine](dashboard-engine.png)

The choice is kept in `/var/opt/enginemon/start.conf`, so an update keeps it. A package without `enginemon-view`
always opens the list.

## Record a log

*Record a log*, in the list or on the full screen, writes values of the engine unit to a file once a second, up to three
hours. Tick the values, press *Start recording*; *Set marker* puts a number into the row of that moment. The row
*General engine logs* ticks one ready set: engine speed, pedal, gear, battery, the Valvetronic angles, valve lift, motor
current and duty, its four monitors, VANOS, temperatures and oil pressure. The recorder runs on its own: leaving the
screen or restarting iDrive does not stop it.

![Recording a log on the full screen: the controls and the live values](log-full.png)

![The same log in the iDrive look](log-screen.png)

- The engine unit's fault codes are read at the start and at the end of every log. Codes only, no descriptions, and
  only the engine unit.
- *Send to nbte.online* hands the logs to App Installer (1.6.52 or newer), which sends them to the car owner's account:
  My cars, Engine logs. There: fault codes, start against end, charts, the CSV file.
- The recorder only reads: `22` (one value) and `19 02 0C` (the fault list). It has no code that writes, clears faults or
  starts a test. It is the one part of this app that sends diagnostic requests, and only while it records.
- Identifiers and scales come from public tables, chosen by the unit's own index. None is checked on a car yet. A value
  the unit refuses or does not have stays empty. The log keeps the raw first reply of every value.

  | Engine unit | Engines | What the ready set gives |
  |---|---|---|
  | DME_BX8 | B38, B46, B48 (F-series) | all 29 values |
  | MEVD17 | N13, N20, N55, S55, N63TU, S63TU | all; the N13 and the early N55 lack some Valvetronic and spread values |
  | MG1 (DME8FF) | later B-engines | all 29 values |
  | MSV90, MSD87 | N52, N54, N74 | 8: speed, pedal, gear, battery, temperatures, VANOS duty |
  | DDE | diesels, F- and G-series | 7: speed, pedal, gear, battery, temperatures, oil pressure |

  Some units are known but have no table here (MSD85, DME9FF, DME98, the i3, two diesels): no log, and the screen says so.
- Files: `/var/opt/enginemon/logs/engine-YYYYMMDD-hhmmss.csv`, the last 20; the choice in `/var/opt/enginemon/log.conf`.

## Status

- 0.6.0, pre-release, not tried in a car yet: the list is the default, *Open full screen* is its first row, the full
  screen has *Record a log* and *iDrive list*. Every button of both looks was pressed with the controller in the
  emulator, against a stand-in engine unit; the numbers in the full-screen pictures are examples.
- 0.5.0, pre-release on nbte.online, not tried in a car yet: *Record a log*. Checked in the emulator against a stand-in engine unit: start, marker, stop,
  send, the ready set, one value on and off, an iDrive restart while recording, both start screens.
- 0.4.0, pre-release, emulator only. Checked in the emulator: with no settings file the entry opens the dashboard;
  *Start screen* in the details switches to List (`start=list` written), Back twice and the entry opens the list
  alone; *Start screen* there switches back and the dashboard opens (focus 1).
- 0.3.0, emulator only, not released. Checked in the emulator: the entry opens the dashboard, a turn switches the
  page, a press opens the details (the dashboard hides: focus 0), Back shows it again (focus 1), Back once more ends
  the program and unsubscribes from CDS. The pictures are the program's own window as the emulator captures it,
  under the HMI's title bar from the same session; on the car the window is placed there by LayerManager
  (`nbte_overlay` area mode), which the emulator does not have.
- 0.2.0 added the details screen's panel. Values in the emulator: road speed, gear, fuel (tank level and range). The
  emulator's Car Data Service sends no engine values; what the car sends is checked on the car next.
- The panel in the picture is the program's own window as the emulator captures it, placed where the car shows the
  panel. The emulator has no LayerManager, so whether the car puts the window into the map screen's panel (surface
  0x202 on layer 0x600) is checked on the car. The coolant key of `engine.temperature` is a guess until then.

## Why it does not slow the head unit

- The full screen is the SDK's app view (`nbte_appview`): a separate process with its own window, not the HMI. The
  plugin only writes a one-line file on shown, focus and hidden. The program looks at its files ten times a second
  and draws only when a value or the page changed. In the emulator it used 0.09 s of CPU in its first minute,
  loading the font included.

- No daemon and no diagnostic requests, except while a log is recorded: the values come from the head unit's own Car Data Service (CDS), the
  source the stock screens use.
- The plugin subscribes to CDS only while its screen is shown and unsubscribes when it is left.
- The CDS callbacks only copy a short text. The list is rebuilt at most twice a second and only when a shown value
  changed. Focus stays where it is.
- Measured in the emulator: HmiMain3D used ~9.5 % CPU with the screen open and ~9.8 % with it closed (20 s each).
- The panel is a separate process, not the HMI. It runs only while the screen is shown (the plugin starts it and
  removes `/dev/shmem/enginemon/panel` on leaving; it ends within 250 ms), looks at the values file four times a
  second and draws only when a value changed. In the emulator it used 0.07 s of CPU in two minutes.
- 0.2.0 with the panel, fuel changed every 5 s: HmiMain3D used 2.7 s of CPU in ~22 s with the screen open and 2.4 s
  in ~20 s with it closed, i.e. the same within the noise.

## How it works

```
CDS property (JSON text, e.g. {"fuel":{"range":542,"reserve":0,"tanklevel":46}})
  --callback while shown--> last text per property --500 ms timer, on change--> em_format --> list row
                                                                         \--> /dev/shmem/enginemon/values
enginemon-panel: values file --250 ms, on change--> em_panel_parse --> em_panel_draw --> own Screen window
enginemon-view:  view (focus 0/1) --> window on/off; values + page --100 ms, on change--> em_dash_draw --> window
```

The full screen (hmiState 17070) holds one list of its pages under the window: the knob stays the HMI's, the list's
selectAction writes `/dev/shmem/enginemon/page`. Its log is hmiState 17090, whose list shares one model with the log
in the iDrive look (17080); the window draws the same rows from `/dev/shmem/enginemon/log.rows`. Text uses the unit's
own UI font, read at run time; without it the SDK's bitmap font.

| Row | CDS property | Shown as |
|---|---|---|
| Engine speed | `engine.RPMSpeed` | `850 rpm` |
| Temperatures | `engine.temperature` | every number it holds, `key value` |
| Torque | `engine.torque` | same |
| Consumption | `engine.consumption` | same |
| Road speed | `driving.speedActual` | `87 km/h` |
| Gear | `driving.gear` | `P R N D`, `D1..D8` |
| Battery | `sensors.battery` | every number |
| Outside | `sensors.temperatureExterior` | every number |
| Fuel | `sensors.fuel` | `46 l, range 542 km` |
| Engine status | `engine.status` | every number |

The first three values of every property go to `/dev/shmem/EngineMon-app.log`, so the formats the car sends can be
read there and given their own layout.

## Build and try

```bash
./build.sh                        # host tests (build/panel.png, build/dash-*.png), QNX plugin and programs, in packages/EngineMon
python3 ../../devtools/nbtdev/nbt_dev.py deploy EngineMon --no-build --from ../../packages/EngineMon
: > /dev/shmem/enginemon/open     # on the head unit: open the screen (dev hook)
```

## Uses

- The nbte SDK in `vendor/nbte` provides the HMI interface ([MIT](vendor/nbte/c/LICENSE)).
- No other libraries.

## Contact

Questions, ideas, bug reports: info@nbte.online. Install the apps on your car: [nbte.online](https://nbte.online).
