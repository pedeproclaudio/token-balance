# Printing

PETG, 0.4 mm nozzle, 15% infill, **no supports**. All files are already in print position.

The 3mf files are ready for the Bambu Lab X1C: open and print. Files 1 and 2 are set for PETG HF, file 3 for PETG Matte. If your PETG is another one, pick its profile before you slice. For other printers, use the STL files with these settings:

| Part | Ready file | STL | Layers | Walls | Brim | Also |
|---|---|---|---|---|---|---|
| Case | [1_case_plate_spring.3mf](../3mf/1_case_plate_spring.3mf) | [case](../stl/token_balance_case.stl) | 0.2 mm | 3 | no |  |
| Battery plate | [1_case_plate_spring.3mf](../3mf/1_case_plate_spring.3mf) | [battery_plate](../stl/token_balance_battery_plate.stl) | 0.2 mm | 3 | no |  |
| Button spring | [1_case_plate_spring.3mf](../3mf/1_case_plate_spring.3mf) | [button_spring](../stl/token_balance_button_spring.stl) | 0.2 mm | 3 | 5 mm, outside only | peel the brim off |
| Power button | [2_power_button.3mf](../3mf/2_power_button.3mf) | [power_button_with_support](../stl/token_balance_power_button_with_support.stl) | 0.1 mm | 3 | no | 100% infill, 30 mm/s |
| Back cover | [3_back_cover.3mf](../3mf/3_back_cover.3mf) | [back_cover](../stl/token_balance_back_cover.stl) | 0.2 mm, and 0.08 mm above 11 mm (pins and supports) | 4 | no | wall generator: Arachne |
| Monitor mount (optional) | STL only | [monitor_mount_optional](../stl/token_balance_monitor_mount_optional.stl) | 0.2 mm | 3 | no |  |

Time and weight: file 1 takes 46 min and 13.4 g, file 2 takes 22 min and 0.8 g, file 3 takes 40 min and 8.8 g. Use a clean nozzle and dry PETG.

All parts were printed and tested on a Bambu Lab X1C with a 0.4 mm nozzle.

Next: the [assembly guide](ASSEMBLY.md).
