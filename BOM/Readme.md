## Master BOM List
| # | Item | Description | Number | Purchase Price (CA$) | Unit Price (CA$) | BOM Price (CA$) |
| - | - | - | - | - | - | - |
| 1 | ESP32-S2 Mini | MCU board | 1 | $12/3 | $4 | $4 |
| 2 | PAW3805ek-cjv1 | IAS sensors | 2 | $35/2 | $17.5 | $35 |
| 3 | Optical Interrupter | dual-channel quadrature scroll encoder | 2 | $4/5 | $0.8| $1.6 |
| 4 | Billiard Ball | the ball | 1 | $10 | $10 | $10 |
| 5 | 3mm Si3N4 Ball | static bearing | 3 | $4/10 | $0.4 | $1.2 |
| 6 | 3x1mm PTFE Tube | scroll ring bearing | about 25cm | $6/150cm | $4/m | $1 |
| 7 | M3x8mm Machine Screw | to secure the Optical Interrupters | 2 | $5/50 | $0.1 | $0.2 |
| 8 | MX Switch Socket | to mount mouse buttons | 4 | $4/10 | $0.4 | $1.6 |
| 9 | MX Switches | mouse buttons | 4 | $4/10 | $0.4 | $1.6 |
| 10 | M4x5x3mm Heat-insert Nut | to secure the trackball | 5 | $3/30 | $0.1 | $0.5 |
| 11 | M4x6mm Screw | to secure the trackball | 5 | $2.5/10 | $0.25 | $1.25 |
| 12 | Dupont 2 Pin Female Cables| 2.54mm pitch, 10cm cable, 26 AWG | about 20 (2 Pin each) | $5/20 | $0.25 | $5 |
| 13 | JST 2 Pin Cable Sets | 1.25mm pitch, 10cm cables, male and female, 26 AWG | 5 pairs | $8/30 pairs | $0.27/pair | $1.5 |
| 14 | USB A-USB C Cable | to connect the device to computer | 1 | $5 | $5 | $5 |

#### Consumable
| # | Item | Description | Reference Price (CA$) |
| - | - | - | - |
| 15 | 3D Print Filament | This consumes significant amount. While PETG is more tough and impact resistant, my PLA+ print works fine so far. | $20/kg |
| 15 | Heat-shrink tubes | 1mm and 3mm to secure some soldering connection | $6/meter |
| 16 | Solder Wire | 0.8mm, 2% rosin core for soldering | $8/50g |
| 17 | 26 AWG Wire | Leftover from connector cables should be suffice | |

#### Tools
| # | Item | Description | Reference Price (CA$) |
| - | - | - | - |
| | 3D Printer | sure you need to print the socket and shell and such | $400 |
| 18 | 60W Soldering Iron | choose one with adjustable temperature, make sure it works with your local electric voltage | $12 |
| 19 | Flush Cutter | wear safety glasses when use it | $5 |
| 20 | Caliper | while I'm using a plastic one, a digital caliper doesn't cost more | $8 |
| 21 | Screw Drivers | Ph1 and Ph2 at least | |
| 22 | Pliers | helps in multiple places, but optional I guess | |
| 23 | Needle File Set | help tidying up the 3D printed models | |
| 24 | Utility Knife | assume everyone has some, helps in refine 3D printed model | |
| 25 | Wire Stripper | while I used lighter, wire stripper should be the professional choice | |
| 26 | Tweezers | help for soldering and organize wires | |


## IAS Sensor Board (PAW3805ek-cjv1 x2)
<img src="PAW3805ek-cjv1.jpg" alt="PAW3805ek-cjv1" width="300">

| Item | Length/ from left (mm) | Width/ from bottom (mm) |
|-|-|-|
| Sensor board | 24.70 | 17.30 |
| Sensor | 10.70 | 9.80 |
| Sensor on board | 11.00 (3.00 on right) | 3.75 (3.75 on top) |
| Focal center on chip | 5.70 | 4.90 |
| Focal center on board | 16.70 | 8.65 |
| Lens lip | 14 | 9 |
| Lens neck | 11.5 | 6 |

## Optical Encoder (x2)
<img src="Optical Interrupter_3.3-5V_LM393.jpg" alt="Optical Interrupter" width="200">

- Dual channel quadrature encoder consists of two individual optical interrupters
- VCC: 3.3-5V; D0: output.  A0 is no use.

## MCU Board (ESP32-S2 Mini)
<img src="ESP32-S2 Mini.jpg" alt="MCU" width="300">

## Static Bearing (3 mm Si3N4 x3)
<img src="3mm_Si3N4.jpg" alt="Bearing" width="80">

## Scroll Ring Bearing (3x1 mm PTFE Tube)
<img src="PTFE Tube.jpg" alt="Scroll Bearing" width="200">

## Ball (57.2mm Billiard Cue Ball)
<img src="57.2mm Ball.jpg" alt="Ball" width="200">

- A bit undersized, measures 56.4mm, though consistent in different dimensions.

## Button Socket (MX Hot-Swappable Socket x4)
<img src="socket.jpg" alt="Socket" width="200">

## Button Switch (MX Keyboard Switch x4)
<img src="switch.jpg" alt="Button" width="200">

- Initial contact resistance is pretty high (about 400+Ω), could be due to long storage and regular brass material.
- Open case, scratch contact, reshape spring to increase force reduces resistance to about 2Ω.

## Heat-insert Nut (M4 OD: 5mm Length: 3mm x5)
<img src="M4xOD5x3 Nut Insert.jpg" alt="Nut Insert" width="200">

- Smaller side (without knurl) should go in first.
- User soldering iron heat without much pressure until 90% sunk, then use metal (e.g., screw driver) to settle finish flat, until cooling down.

## Screw (M4x6mm x5)
<img src="M4x6 Screw.jpg" alt="Screw" width="200">

- Measures well, though outer thread is a bit undersized, about 3.7-3.8mm.

<!--
## xx
<img src="xx.jpg" alt="xx" width="200">

## xx
<img src="xx.jpg" alt="xx" width="200">

## xx
<img src="xx.jpg" alt="xx" width="200">
-->
