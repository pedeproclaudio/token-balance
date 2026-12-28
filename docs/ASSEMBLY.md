# BEGIN HERE

Get these things first. Then build it in 8 steps. The same guide to print: [ASSEMBLY.pdf](ASSEMBLY.pdf).

## Print these

|  | What | Details |
|---|---|---|
| <img src="images/parts_case.jpg" width="150" alt="Case"> | **1x Case** | The ring around the screen |
| <img src="images/parts_back_cover.jpg" width="150" alt="Back cover"> | **1x Back cover** | Holds the speaker |
| <img src="images/parts_battery_plate.jpg" width="150" alt="Battery plate"> | **1x Battery plate** | Goes between board and battery |
| <img src="images/parts_button_spring.jpg" width="150" alt="Button spring"> | **1x Button spring** | Pushes the button back |
| <img src="images/parts_power_button.jpg" width="150" alt="Power button"> | **1x Power button** | With a peel-off support |
| <img src="images/parts_monitor_mount.jpg" width="150" alt="Monitor mount"> | **1x Monitor mount** | Optional. Needs mounting tape |

Print files and settings: see [Printing](PRINTING.md).

## Buy these

|  | What | Details |
|---|---|---|
| <img src="images/parts_board.jpg" width="150" alt="Round touch screen board"> | **1x Round touch screen board** | Waveshare ESP32-S3-Touch-AMOLED-1.75. 1.75 inch, without GPS. It comes with the speaker<br>[Buy: board](https://link.amazon/B02Ym3OcT) |
| <img src="images/parts_battery.jpg" width="150" alt="Battery"> | **1x Battery** | LiPo 803040, 3.7 V, 1000 mAh, with protection circuit and a plug that fits the board. At most 8.1 mm thick, with tape if you use it<br>[Buy: battery](https://link.amazon/B07C1ALdl) |
| <img src="images/parts_usb_adapter.jpg" width="150" alt="Magnetic USB-C adapter"> | **1x Magnetic USB-C adapter** | Straight. The tip stays in the puck, the other half goes on the cable<br>[Buy: magnetic adapter](https://link.amazon/B0fDyCvbH) |
| <img src="images/parts_insert.jpg" width="150" alt="Insert M2.5 x 4 x 4"> | **2x Insert M2.5 x 4 x 4** | Heat-set, brass. Goes into the back cover<br>[Buy: Bambu Lab AB011](https://us.store.bambulab.com/products/round-threaded-brass-heat-insert-nut?id=42410687496328) |
| <img src="images/parts_screw_m25x6.jpg" width="150" alt="Screw M2.5 x 6"> | **2x Screw M2.5 x 6** | Flat head (FHCS). Closes the puck<br>[Buy: Bambu Lab AA078](https://us.store.bambulab.com/products/m2-5-flat-head-cap-machine-screws-fhcs-1?id=42376309211272) |
| <img src="images/parts_screw_m2x4.jpg" width="150" alt="Screw M2 x 4"> | **2x Screw M2 x 4** | Flat head (FHCS). Holds the battery plate<br>[Buy: Bambu Lab AA178](https://us.store.bambulab.com/products/m2-flat-head-cap-machine-screws-fhcs-1?id=42376307900552) |
| <img src="images/parts_tape.jpg" width="150" alt="Thin double-sided tape (optional)"> | **1x Thin double-sided tape (optional)** | Keeps the battery in place. It also works without |

## Tools

|  | What | Details |
|---|---|---|
| <img src="images/parts_soldering_iron.jpg" width="150" alt="Soldering iron"> | **Soldering iron** | For the 2 inserts |
| <img src="images/parts_screwdriver.jpg" width="150" alt="Small hex screwdriver"> | **Small hex screwdriver** | To fit the M2 and M2.5 screws |

## Load the firmware first, while the board is bare

1. Download [`token_balance_v1.6.11_usb.bin`](https://github.com/pedeproclaudio/token-balance/raw/main/firmware/bin/token_balance_v1.6.11_usb.bin).
2. Connect the board to the PC with a USB-C data cable and open the [web flasher](https://espressif.github.io/esptool-js/) in Edge or Chrome.
3. Write the file at address `0x0`. Unplug and plug the board again: the screen must turn on.

Details: [README, step 1](../README.md#1-put-the-firmware-on-the-board).

## 1. Prepare the parts

Bend the two halves of the support down and peel them off. Only the button stays.

Press the 2 inserts into the cover with the soldering iron. Let it cool.

![Prepare the parts](images/step1_prepare.jpg)

## 2. Screw the battery plate to the board

Lay the board on a soft cloth, screen down. Put the plate on top and add the 2 **M2 x 4** screws.

![Screw the battery plate to the board](images/step2_plate.jpg)

## 3. Slide the spring into the plate

Push until it locks. The two dots face up.

![Slide the spring into the plate](images/step3_spring.jpg)

## 4. Battery and plugs

Put the battery on the plate, far from the spring (thin tape is optional). Then connect the two plugs.

Check that **+ and -** of the battery plug match the board, and never pinch or puncture the battery.

![Battery and plugs](images/step4_battery.jpg)

## 5. Drop the button into the case

Hold the case with the button hole facing **down**. Drop the button in from inside. It must move freely.

![Drop the button into the case](images/step5_button.jpg)

## 6. Push the whole set into the case

Keep the hole facing down. Push the set in and turn it a little until the USB port lines up with the opening. If the spring stops at the edge, press it in with a fingernail.

Put the magnetic tip in the USB port to lock the position. Then press the button until it clicks.

![Push the whole set into the case](images/step6_set.jpg)

## 7. Speaker and cable

Press the speaker into the cover, sound side to the slots. Push the cable into the 4 clips, one wire at a time.

**Never leave a wire on top of a clip.** Tuck the spare cable on top of the speaker plug.

![Speaker and cable](images/step7_speaker.jpg)

## 8. Close

The 2 pins go into the 2 grooves. Keep the wires off the tab between the 2 plugs: the cover rests there. Close by hand and **never force it**: if it does not close, a wire is in the way.

Add the 2 **M2.5 x 6** screws, never longer.

![Close](images/step8_close.jpg)

## 9. Hang it behind the monitor (optional)

Stick the mount to the back of the monitor with mounting tape and put the magnetic cable in it. The puck snaps on. Then slide the small tongue down behind the puck.

![Hang it behind the monitor (optional)](images/side_view.jpg)

## Done

![The finished puck](images/finished.jpg)

Next: [connect it to your Wi-Fi](../README.md#3-connect-it-to-your-wi-fi).
