# musicDevice
A small MIDI capable keypad powered by an esp32-s3 for native USB compatibility

<img width="555" height="371" alt="Screenshot 2026-10-25 173044" src="https://github.com/user-attachments/assets/5828e6e9-7e5c-4425-8be3-18b6c7b702eb" />


Components
- EC11 Rotary encoder
- SK6812 MINI-E neopixels
- Bourns Slide Potentiometers
- Kailh Choc Low-Profile Switches
- Waveshare esp32 s3

The midi keys are built to be activated by capacitive touch based on the exposed copper on the PCB

I built this since I don't have a lot of space for an entire keyboard, so something simple can hopefully allow me to get something ready quickly if necessary
The lights on the back should also add a nice touch and some element of customizability

<img width="389" height="356" alt="pcb back Screenshot 2026-10-24 101311" src="https://github.com/user-attachments/assets/3d34d932-b2f9-44b4-95b4-2954b8a09a07" />



### Usage

While I planned on using some more developed firmware, I made a debug setup using the usb-midi library included with the esp32's arduino library, and it seems to do what I need well enough. I quite liked using the arduino version since I got more developer control and it was easier to understand, so the source file that has been tried and tested is available in `Code/arduino-midi-usb/`


~~Use [kmk firmware](https://github.com/KMKfw/kmk_firmware/tree/main) to get a circuitpython environment for the device to use the mechanical keyboard
MIDI configuration is dependent on the user's configuration, and I didn't really bother with trying to get it to run, but it should work since this project uses a standard waveshare esp32 s3

I had accidently ordered only one sliding poteniometer so I have a build flag that uses the extra pin as a button for the rotary encoder. This can be changed by changing the `USE_GPIO4_BTN` build flag to 0 (or removing it)

- Because of this, I was thinking of using that extra pin as a data pin for a shift register, and the code for that is found in `Code/arduino-midi-usb-74ls165/`, but I don't intend on updating it any further.

### 3D Casing
Included in the `\3dModels\` directory are another two directories, one (`\editable\`) with the original editable kicad file for the enclosure. The other (`\printable\`) is where print ready 3mf files for the case are provided

#### (with intended setup, found in `\3dModels\printable\`)
<img width="833" height="500" alt="Screenshot 2026-10-25 184453" src="https://github.com/user-attachments/assets/af30f714-0aff-44b3-af97-6220086148f7" />

I had ordered the wrong sized parts while building so I have adjusted the 3d model to fit my casing... It does have some adjustments to make it slightly nicer, such as 'mounting' holes where the potentiometer wouldv'e been to make it more secure, and a filleted top case, but otherwise it is much the same to the ideal setup seen above.

#### (with mistake, found in `\3dModels\printable\misorder-version`)

<img width="1274" height="715" alt="Screenshot 2026-12-05 134249" src="https://github.com/user-attachments/assets/00557679-775f-47b0-95b8-d5fb2afbb148" />

<img width="1277" height="721" alt="Screenshot 2026-12-05 134314" src="https://github.com/user-attachments/assets/8a061a91-b16f-4082-aefb-61e38210e237" />

<img width="1277" height="719" alt="Screenshot 2026-12-05 134332" src="https://github.com/user-attachments/assets/2cda6be3-99f2-4f09-96df-70ca92424a4e" />

<img width="775" height="627" alt="Screenshot 2026-12-05 134406" src="https://github.com/user-attachments/assets/c951bb08-13ec-42dd-8d2e-2c0f43dcc629" />



The lid is meant to be easily sit on top with ample (hopefully) clearance. I'm using it just for basic dust protection when the project is not in use and sitting in the open. It can be opened by holding on to the grip on the bottom and the space for the usb port and pulling apart. If the clearance isn't great it should be easy enough to sand/grind down the edges until it gives a good seal.
To give grip I would also recommend sticking some rubber padding on the bottom so the device can sit on a desk with needing to be held with another hand or something whenever you have to use the potentiometer.


### Schematic
<img width="1028" height="599" alt="Schematic photo" src="https://github.com/user-attachments/assets/565a2f12-b8b3-410e-915e-fccc523032d8" />
* I bought the incorrect size pot so only 1 fits on the pcb. That's why the sliding pot is removed as seen above, and only one is used in the arduino code. (The spot intended for RV2 went to Switch 4 > the rotary encoder button)
<br>
* I had planned on potentially adding a PISO shift register for more switches, but decided against it. That is why it is removed in the above

### PCB

<img width="842" height="623" alt="Screenshot 2026-12-01 221238" src="https://github.com/user-attachments/assets/5d6c9c19-9971-4712-b6e4-b88512e762ab" />


[![View PCB on KiCanvas](https://hack.club/pcb-badge)](https://kicanvas.org/?repo=https://github.com/antelliJ/pcbMidi/tree/main/PCB)

### Bill of Materials

| Ref | Qty | Suggested Component | Price (USD)|  Purpose | Supplier |
|---------|---|---------------------------------|---|-----------------------------------------------------------| -- |
| D1-D3   | 3 | SK6812 mini-e                   | 0.24 | Addressable LEDs behind keycaps | [JLCPCB](https://jlcpcb.com/partdetail/SK6812MINI-E/C5149201)  [Aliexpress](https://www.aliexpress.com/item/1005005193716172.html)                         |
| RV1-RV2 | 2* | Bourns PTA1543                  | 5.1 | Sliding potentiometer| [Mouser](https://www.mouser.ca/en/ProductDetail/Bourns/PTA1543-2015CIA103) [Aliexpress](https://www.aliexpress.com/item/1005003684684538.html)                                     |
| SW1-SW3 | 3 | Kailh Choc Low-Profile Switches | 7.95 | Nice mechanical keys| [Aliexpress](https://www.aliexpress.com/item/1005006120461718.html)                                      |
| SW4     | 1 | EC11 Rotary Encoder | 1.75 | knob             | [Aliexpress](https://www.aliexpress.com/item/1005007644083514.html) -- I Possess                                                      |
| U1      | 1 | Waveshare ESP32-S3-Zero         | 7.61 |  Small form factor esp32, and is natively supported by KMK | [Aliexpress](https://www.aliexpress.com/item/1005012733231291.html) |
PCB | 5 |  | 4.00 | JLCPCB | [JLCPCB](https://jlcpcb.com/) 
Total Components | $26.65 | | | | |

*I only bought one of the incorrect size so the build photos will show a slightly different model, and only one sliding pot is used in the arduino code, the other is used as a switch for the rotary encoder

### References
Based on the tutorial created by [KaiPerira](https://github.com/KaiPereira/midi-keypad)

Includes the [kmk firmware](https://github.com/KMKfw/kmk_firmware/tree/main) repository (though its unused)


#### Ai Declaration
- Test circuitPython code was created by chatGPT
- Used an LLM for the arduino sketch to figure out how to use the usbMIDI library since I've never used that library before
