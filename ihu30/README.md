# Lysview for the IHU 3.0

<p align="center">
  <a href="https://paypal.me/Zephyre195"><img src="../art/donate.svg" width="860" alt="Enjoying Lysview? Help fund new features and bug fixes. Donate with PayPal"></a><br>
  <sub><b>Your donation helps the development of new features and bug fixes.</b><br>Lysview is free for everyone. Donating is optional, and does not buy a particular feature, support or early access.</sub>
</p>

CarPlay in full view on the older head unit, the **IHU 3.0**: 748 × 856 pixels instead of the car's own 748 × 480. Beside it a home screen with a
car, News, Wikipedia, a Browser and Lights off. By **[kaamo5](https://github.com/kaamo5/lysviewv2.0)**, who adapted Lysview to this unit.

For an IHU 3.2 there are [Lysview](../README.md) and [Lysview CarPlay](../carplay/README.md). Those do not run on a 3.0: its processor is another one.

> [!WARNING]
> **0.2.0-beta is not properly tested yet. Try it parked first.** The car's hardware decoder has run in one car for a quarter of an hour. How CarPlay comes back after
> the reversing camera, 60 pictures a second and the finer picture have only run in an emulator. The camera uses the same layer of the screen: put the car in reverse with
> CarPlay on the screen, and once more while CarPlay starts. **If the camera is late or covered, do not use the app while driving.**

It has no Android Auto, weather, fuel prices or car data. YouTube is on the home screen but cannot be opened.

## Using it

1. Open Lysview and tap **Open full view**, then **CarPlay full view**.
2. If the iPhone was connected before Lysview started, CarPlay opens small. Unplug the iPhone and connect it again.
3. The car's home button leaves it. Use CarPlay only in Lysview while Lysview runs.

**Your own car on the home screen**: save its picture as `car.png` (at most 8 MB and 4 million points) in a folder `lysview` on a USB stick, and plug it in while Lysview is open.

**Settings**: *60 pictures a second* instead of 30, or a *Finer picture* of 940 × 1080. One of the two, from the next time the iPhone is connected. Neither has been tried in a car.
If the car's decoder does not take the picture, Lysview goes on with the processor.

**The iPhone's map on the driver display**: turn on *Map from the iPhone* in the settings, then connect the iPhone again and choose the map view for the driver display
in the car. It is off at first, and stays as you set it when the car restarts. It needs a car whose driver display can show the map. After two crashes in a row, one just as the map came onto the display, three iPhones that sent no map, or some
starts without a map it pauses itself, until you turn it off and on. If a part of the map gets lost, it is gone until the iPhone is connected again.

> [!WARNING]
> **The map is new. Try it parked first.** It has run in one car, on two days, for up to six minutes at a time. Turning it off while it shows, and keeping it over a restart of the
> head unit, have only run in an emulator. If the driver display or CarPlay behaves oddly, turn the map off and restart the head unit.

Lysview for the 3.0 keeps the logs of its last runs on the head unit. It copies them to a USB stick only if that has a folder `lysview`, and sends them nowhere.
If the car has another CarPlay library than the one Lysview knows, turning the map on also puts a copy of that library's code there (`library.bin`). It is Volvo's: do not post it.

## Good to know

* It is the same app as in kaamo5's own repository, which this one takes the place of. In Homebrew, remove that repository and add `Zephyre195/lysviewv2.0`.
* `python build.py ihu30` in the folder above makes the package, `python build.py ihu30 usb AA` a file for a USB stick too.
* The package in [../packages](../packages) is the one that kaamo5 published. It is 0.2.0-beta. The code here is newer: the map is not in that package.
* `python ihu30/tests/test_unit.py` and the others in [tests](tests) run it on a PC, with stand-ins for the head unit, also by kaamo5. Each says at its top what it needs.
* The map's tests need the `DipoClient.dll` of an IHU 3.0. It is Volvo's and not here: `LYSVIEW_LIB` says where yours is, and without it they are left out.
* `view/`, `web/` and `h264/` are for the 3.0 only. FFmpeg, the build tools and `stb` are shared with the other apps.

Licence and credits: [NOTICE.txt](NOTICE.txt).
