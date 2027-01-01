# Token Balance

A small round puck that shows how much of your Claude plan you have used, with a pixel-art companion that reacts to what Claude Code is doing. You can also answer Claude's permission requests by touch.

**On MakerWorld:** [Claude Code Desk Buddy (ESP32)](https://makerworld.com/en/models/3951636-claude-code-desk-buddy-esp32). Like it, post your print and ask for the next companion there.

![A white cat behind the puck, and the puck in a hand while Claude Code is running a command](docs/images/cover.jpg)

- **Usage at a glance:** 5-hour session, weekly limit and time until the session resets
- **3 companions, 507 word animations:** Flora the cat, a capybara and a koala each act out 169 of Claude Code's spinner words, plus 15 moods
- **Allow / Deny on the puck**, sounds, rest screen with clock and weather, auto-rotate, battery, updates over Wi-Fi

![Claude asks to run a command, and the puck after a tap on Allow](docs/images/allow.jpg)
![Companions](docs/images/companions.jpg)
![Screens](docs/images/screens.jpg)

## How it hangs

![Side view of the puck behind a monitor, attached and pulled off](docs/images/side_view.jpg)

A small printed mount sticks to the back of the monitor and holds a magnetic USB-C cable. The other half of the magnet, the tip, stays in the puck. Bring the puck close and it snaps on and charges. Pull it off and it keeps running on its battery. The mount is optional: the puck also works anywhere else on the same magnetic cable or on its battery.

![The printed mount seen from behind the monitor, and the puck seen from the front](docs/images/monitor_mount.jpg)

![Exploded view with all the parts](docs/images/inside.jpg)

## Using it

| Do this | What happens |
|---|---|
| Swipe | Turns the picture 90°, when auto-rotate is off |
| Double tap | Next companion. After the koala comes a plain screen with only the numbers |
| Hold for about a second | Opens the settings |
| Tap Allow or Deny | Answers Claude's permission request |
| Touch the rest screen | Wakes it up |
| Short press on the power button | Screen off or on |
| Two quick presses on the power button | Pocket lock: a padlock shows, the screen turns off and touch does nothing. Two quick presses again, or the cable, unlock it |

### Rotation

![The same picture stays upright in four positions](docs/images/rotation.jpg)

- **Auto-rotate on:** turn the puck and the picture follows. Swipes do not turn it. Lying flat on the desk, the picture stays as it was.
- **Auto-rotate off:** the picture stays fixed. Each swipe turns it another 90°, and the puck remembers the position.

### Settings

![The settings screens](docs/images/settings.jpg)

Hold the screen to open the settings. Swipe left or right to move between them, tap to change the value, and tap **Save & exit** when you are done.

| Setting | Options |
|---|---|
| Brightness | 5 levels |
| Night dim | On (22h to 7h) or off |
| Screen off | Never, or after 5, 15 or 30 minutes |
| Rest screen | Clock, weather, clock + weather, companion nap, all in one, or screen off |
| Rest after | 5, 10, 20 or 30 minutes idle |
| Companion | Flora, Capybara, Koala or none |
| Auto-rotate | On, or off (swipe to turn) |
| Sounds | On or off |
| Approve on puck | On or off |
| Usage refresh | Every 1, 5, 10, 20 or 30 minutes. How often the PC asks Claude for new numbers, see [step 4](#4-connect-it-to-claude-code) |
| Units | °C or °F |
| Clock | 12 or 24 h |
| Microphone | Not used yet |
| Wi-Fi | Tap to add a network. The puck restarts and opens its **Puck-Setup** network |
| Info | Firmware version and the puck's address |

**All in one** shows the clock and the weather with your companion asleep below, in that same weather.

Most of these are also on the puck's own web page: open its address in a browser.

## What you need

| Part | Notes | Link |
|---|---|---|
| 1x Waveshare ESP32-S3-Touch-AMOLED-1.75 | Round touch screen board, 1.75 inch, the version without GPS. Other sizes do not fit. It comes with the speaker | [Board](https://link.amazon/B02Ym3OcT) |
| 1x LiPo battery 803040, 3.7 V, 1000 mAh | With protection circuit and a plug that fits the board. At most 8.1 mm thick, with tape if you use it | [Battery](https://link.amazon/B07C1ALdl) |
| 1x magnetic USB-C adapter, straight | Body about 12.9 x 8.1 mm. The tip stays in the puck, the other half goes on the cable | [Magnetic adapter](https://link.amazon/B0fDyCvbH) |
| 2x heat-set insert, M2.5 x 4 x 4 | For the back cover | [Bambu Lab AB011](https://us.store.bambulab.com/products/round-threaded-brass-heat-insert-nut?id=42410687496328) |
| 2x screw M2.5 x 6, flat head (FHCS) | Closes the puck. Never longer, they point towards the battery | [Bambu Lab AA078](https://us.store.bambulab.com/products/m2-5-flat-head-cap-machine-screws-fhcs-1?id=42376309211272) |
| 2x screw M2 x 4, flat head (FHCS) | Holds the battery plate | [Bambu Lab AA178](https://us.store.bambulab.com/products/m2-flat-head-cap-machine-screws-fhcs-1?id=42376307900552) |
| Thin double-sided tape (optional) | Keeps the battery in place, it also works without. The optional monitor mount needs mounting tape | |
| Printed parts in PETG | Case, back cover, battery plate, button spring, power button. See [Printing](docs/PRINTING.md) | |
| Soldering iron and small hex screwdriver | For the inserts and the screws | |
| A Windows PC with Claude Code | The installer is Windows only for now | |

## 1. Put the firmware on the board

Do this first, with the bare board: no battery connected and nothing assembled yet. The BOOT button is hard to reach later.

1. Download [`token_balance_v1.6.11_usb.bin`](firmware/bin/token_balance_v1.6.11_usb.bin).
2. Connect the board directly to the PC with a USB-C **data** cable (no hub).
3. Open the [ESP web flasher](https://espressif.github.io/esptool-js/) in Edge or Chrome and click **Connect**. If nothing shows up, hold the BOOT button while you plug in the cable.
4. Set the flash address to `0x0`, choose the file and click **Program**.
5. Unplug and plug the board again. The screen must turn on.

Once the puck is on your Wi-Fi, updates need no cable: open `http://<puck address>/update` and choose the `_ota.bin` file.

## 2. Print and assemble

Print in **PETG** with a 0.4 mm nozzle. Your slicer does not need to add supports. All the parts on one plate, ready to print: [MakerWorld](https://makerworld.com/en/models/3951636-claude-code-desk-buddy-esp32).

| Ready for the Bambu Lab X1C | What is in it |
|---|---|
| [`1_case_plate_spring.3mf`](3mf/1_case_plate_spring.3mf) | Case, battery plate and the small spring for the button |
| [`2_power_button.3mf`](3mf/2_power_button.3mf) | Power button, standing on a support that you peel off |
| [`3_back_cover.3mf`](3mf/3_back_cover.3mf) | Back cover, with thinner layers on its pins and screen supports |

For another printer, or for the optional monitor mount, use the files in [`stl`](stl). Settings and print times: [Printing](docs/PRINTING.md).

The power button is a separate round part. It goes into the case from the inside, before the board, and a small printed spring on the battery plate keeps it in place. It clicks the switch on the board, and a little play is normal.

Then follow the [assembly guide](docs/ASSEMBLY.md), with a picture for every step.

Take care with the LiPo battery: use a cell with a protection circuit, never pinch or puncture it, ask someone who knows if you are not sure, and stop using the puck if it ever bulges.

## 3. Connect it to your Wi-Fi

1. On your phone or PC, join the Wi-Fi network **Puck-Setup**.
2. Open `http://192.168.4.1`, choose your network (2.4 GHz) and save.
3. The puck restarts. Hold the screen to open the settings; the last page, **Info**, shows its address.

## 4. Connect it to Claude Code

1. Install [Claude Code for the terminal](https://code.claude.com/docs/en/setup), even if you only use the Claude desktop app. The puck gets its numbers from it.
2. Open a new terminal, run `claude auth login` and sign in to your Claude account. You do this once. The sign-in of the desktop app is separate and does not count. If Windows does not find `claude`, follow the PATH note that its installer showed.
3. Download this repository (**Code > Download ZIP**) and unzip it.
4. Run `windows\install.bat`.
5. Restart Claude Code. The numbers show up after Claude's first reply.

**The companion moves, but the numbers are missing or old?** Claude Code is probably signed out. This can happen after the PC was off for a few days. Run `claude auth login` again: with the Claude desktop app open, the numbers come back at the next **Usage refresh**. While that app is open and the puck is on, Windows also shows one notification when the sign-in is lost.

**PC off?** The puck keeps the last numbers and updates when the PC is back and the Claude desktop app is open, or when you use Claude Code in a terminal. Use on your phone or on the web counts too, because the limits belong to your account.

If the installer cannot find the puck, open `%USERPROFILE%\.claude\puck\config.txt`, set `host=` to the puck's address and run `install.bat` again.

**What the installer changes:** it backs up your Claude Code `settings.json`, sets the status line (replacing one you may already have), adds hooks for the animations and permission requests, and creates a scheduled task. `windows\uninstall.bat` removes all of it. It does not bring back a status line you had before: that one is in the backup, `settings.json.before-puck`.

**What the task does:** once a minute, and only while the Claude desktop app is open, it asks the puck how old its numbers are. When they are older than the **Usage refresh** time you chose on the puck (5 minutes unless you change it), or when the 5-hour session is over, it asks Claude Code for a one-word reply and sends the new numbers to the puck. Each of these replies uses a tiny bit of your plan, so a longer time uses less. If the puck is off or away, nothing is asked.

**Updating from an older version?** Run `install.bat` again too. The old task does not know the **Usage refresh** setting and does not warn you when Claude Code is signed out.

## Privacy and security

- The puck never reads your Claude login or token. The numbers come from Claude Code itself.
- The puck's web page has **no password**. Anyone on the same Wi-Fi can change its settings or update it, and messages to it are not encrypted. Use it on a network you trust. You can turn off **Approve on puck** in the settings.
- For the weather, the puck asks [ip-api.com](https://ip-api.com) for its approximate location (unless you type a city) and [Open-Meteo](https://open-meteo.com) for the forecast.

## Build it yourself

With `arduino-cli` and the ESP32 core 3.3.10, from this folder:

```
arduino-cli compile --fqbn "esp32:esp32:esp32s3:FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,PSRAM=opi,CDCOnBoot=cdc" --libraries firmware/libraries --output-dir build firmware/puck_fw
```

The message "error occurred adding prototypes: line too long" is harmless.

## License

**Personal use only.** You can print, build and use Token Balance for yourself. Selling, sharing the files or printed parts, and making remixes are not allowed. This covers the 3D files, the firmware, the scripts and the artwork. Full text: [LICENSE](LICENSE).

Want to do more with it? Open an issue or leave a comment on [MakerWorld](https://makerworld.com/en/models/3951636-claude-code-desk-buddy-esp32).

Libraries and fonts keep their own licenses, see [THIRD_PARTY.md](THIRD_PARTY.md).

Unofficial fan project, not affiliated with or endorsed by Anthropic.
