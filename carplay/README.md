# Lysview CarPlay

<p align="center">
  <a href="https://paypal.me/Zephyre195"><img src="../art/donate.svg" width="860" alt="Enjoying Lysview? Help keep it on the road. Donate with PayPal"></a><br>
  <sub>Lysview is free. A donation by PayPal is optional and does not buy features, support or early access.</sub>
</p>

CarPlay in full view, and nothing else: 748 × 856 pixels instead of the car's own 748 × 480, with up to 60 pictures a second. Open the app and
CarPlay is there. No dashboard, no settings. For those there is [Lysview](../README.md). **Install one of the two, not both.**

* For an **IHU 3.2** with CarPlay enabled; for a 3.0 there is [Lysview for IHU 3.0](../ihu30/README.md). With any other CarPlay program it changes nothing and says so. By cable, as the car's own CarPlay.
* **Full size**: with the iPhone connected already when the app starts for the first time, CarPlay is small. Unplug the iPhone and connect it again.
* The car's home button leaves it. After the camera or a call it comes back by itself.
* While it is installed, use CarPlay in this app: the car's own CarPlay view can stay black. To go back, remove the app in Homebrew and restart the head unit.

This version has not been tried in a car yet. Its CarPlay is the code of Lysview, which has.

`python build.py carplay` in the folder above makes the package, `python build.py carplay usb AA` a file for a USB stick too. The code is that of
[../view](../view), without what [none.c](none.c) stands in for. Licence and credits are those of Lysview's CarPlay: see [NOTICE.txt](NOTICE.txt).
