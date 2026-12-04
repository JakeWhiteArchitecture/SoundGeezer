# Getting the board to show up inside VirtualBox

For a Claude Code session (or a person) running inside a VirtualBox VM that
cannot see the Waveshare ESP32-S3-ePaper-1.54 on USB.

Nothing here has been tried on this particular machine. The board facts come
from Waveshare's demo code (see [HARDWARE.md](HARDWARE.md)); the VirtualBox
steps are standard practice. Work down the list and stop at the first thing
that fixes it.

## 1. What you are looking for

The board's USB-C port is wired straight to the ESP32-S3's built-in USB. There
is no separate USB-to-serial chip (no CH340/CH343/CP210x), so no vendor driver
is needed on Linux or macOS.

| | |
|---|---|
| USB vendor ID | `303a` (Espressif) |
| USB product ID | `1001` normally ("USB JTAG/serial debug unit") |
| USB speed | USB 2.0 full-speed (12 Mbit/s). It is not a USB 3 device. |
| Linux device | `/dev/ttyACM0` (driver `cdc_acm`, built into normal kernels) |
| Windows device | a `COMx` port ("USB Serial Device" / "USB JTAG/serial debug unit") |

**Drivers.** None needed on Linux, macOS or Windows 10/11: the board is a
standard USB serial (CDC ACM) device. Windows 7/8 need Espressif's driver. On
Windows a second "USB JTAG/serial debug unit" entry may show a warning triangle;
that is the debug interface, which flashing does not use. For VirtualBox
passthrough the host needs no driver at all. What matters is the guest, and a
Linux guest has `cdc_acm` built in (`sudo modprobe cdc_acm` on a stripped-down
kernel).

The product ID is `1001` both when the firmware is running and in download
mode, as long as the firmware uses the default USB mode (ours does). The board
still **disconnects and reconnects** every time it resets, which is what trips
VirtualBox up.

## 2. Check the host first

If the host operating system cannot see the board, the VM never will.

- Linux host: `lsusb | grep -i 303a` and `dmesg | tail` just after plugging in
- macOS host: `ls /dev/cu.usbmodem*`
- Windows host: Device Manager → Ports (COM & LPT)
- Any host: `VBoxManage list usbhost` should include an Espressif entry

If nothing appears on the host:

- **Cable.** Many USB-C cables are charge-only. Try one known to carry data.
- **Power.** On USB the board is always powered. The e-paper screen keeps
  its last picture even with no power, so the screen tells you nothing
  about whether the board is on.
- **Port.** Plug straight into the computer, not through a hub or dock.
- **Force download mode.** Hold BOOT, plug in the USB cable, then let go. The ROM bootloader always
  enumerates, even if the firmware on the board is broken.

## 3. VirtualBox settings (on the host, VM shut down)

1. VM Settings → USB → tick **Enable USB Controller** → choose
   **USB 3.0 (xHCI)**. VirtualBox 7 has this built in. VirtualBox 6 needs the
   Extension Pack of exactly the same version.
   The board itself is a USB 2.0 full-speed device, so any controller type
   can carry it. If xHCI gives trouble (device attaches then drops, or never
   appears in the guest), shut the VM down and try **USB 2.0 (EHCI)**, then
   **USB 1.1 (OHCI)**. The physical socket on the host does not matter.
2. Add a USB filter with **only the Vendor ID** filled in: `303a`. Leave
   Product ID, Revision, Serial, Manufacturer and Port blank. A filter with a
   product ID or serial number loses the board when it re-enumerates.
3. Linux hosts only: the host user must be in the `vboxusers` group, then log
   out and back in (or reboot):

   ```bash
   sudo usermod -aG vboxusers "$USER"
   ```

The same thing from the command line (replace `VM NAME`):

```bash
VBoxManage modifyvm "VM NAME" --usbxhci on
```

```bash
VBoxManage usbfilter add 0 --target "VM NAME" --name Espressif --vendorid 303a
```

With the VM running you can also attach by hand: VirtualBox menu → Devices →
USB → tick the Espressif device. If it is greyed out, something on the host has
it open (Arduino IDE, a serial monitor, another VM) or `vboxusers` is missing.
On a Windows host, close anything using the COM port first.

## 4. Inside the VM (Linux guest)

Unplug and replug the board after starting the VM, then:

```bash
lsusb | grep -i 303a
```

```bash
ls -l /dev/ttyACM*
```

```bash
sudo dmesg | tail -20
```

If `lsusb` shows it but flashing fails with "permission denied":

```bash
sudo usermod -aG dialout "$USER"
```

Log out and in again after that. PlatformIO's udev rules also help:

```bash
curl -fsSL https://raw.githubusercontent.com/platformio/platformio-core/develop/platformio/assets/system/99-platformio-udev.rules | sudo tee /etc/udev/rules.d/99-platformio-udev.rules
```

```bash
sudo udevadm control --reload-rules && sudo udevadm trigger
```

If the port appears and then vanishes or is "busy", two services are known to
grab new serial ports:

```bash
sudo systemctl disable --now ModemManager
```

```bash
sudo apt remove brltty
```

## 5. Flashing through a VM

Automatic reset into download mode often fails through USB passthrough because
the board drops off the bus for a moment and esptool times out.

- Put the board in download mode by hand (hold BOOT, plug in, release), then
  run the upload. After it finishes, unplug and replug to start the firmware.
- In `firmware/platformio.ini` you can pin the port: `upload_port = /dev/ttyACM0`.
- A slower `upload_speed = 115200` is more forgiving than 921600.

## 6. If passthrough will not work at all

**Option A: flash once from the host, then go wireless.** This is the easiest,
and Phase 1 is designed for it (only the first flash needs USB).

1. Build in the VM: `pio run -e soundgeezer` inside `firmware/`.
2. Copy `firmware/.pio/build/soundgeezer/` to the host (shared folder).
3. On the host, with esptool installed (`pip install esptool`), run the
   command below from that folder. `boot_app0.bin` is in the PlatformIO
   package folder
   `~/.platformio/packages/framework-arduinoespressif32/tools/partitions/`.

   ```bash
   esptool.py --chip esp32s3 --port PORT --baud 460800 write_flash 0x0 bootloader.bin 0x8000 partitions.bin 0xe000 boot_app0.bin 0x10000 firmware.bin
   ```

   Or use Espressif's browser flasher (Chrome or Edge, no install):
   https://espressif.github.io/esptool-js/ with the same four files and offsets.
4. After that, update over Wi-Fi from the VM: `pio run -e soundgeezer_ota -t upload`.

   The VM's network adapter must be **Bridged**, not NAT. Over-the-air upload
   needs the board to connect back to the computer doing the upload, and NAT
   blocks that.

**Option B: share the serial port over the network.** esptool ships a small
server for this. On the host:

```bash
esp_rfc2217_server.py -p 4000 PORT
```

In the VM, use `rfc2217://HOST_IP:4000?ign_set_control` as the port (for
example `upload_port` and `monitor_port` in `platformio.ini`). With NAT
networking the host is usually `10.0.2.2`.

**Option C: skip the VM for flashing.** PlatformIO runs natively on Windows,
macOS and Linux. Clone the repo on the host and flash from there.

## 7. Report back

If it is still stuck, these four outputs say where the problem is:

```bash
VBoxManage list usbhost
```

```bash
VBoxManage showvminfo "VM NAME" | grep -i -A8 usb
```

```bash
lsusb
```

```bash
sudo dmesg | grep -i -E "usb|cdc_acm|ttyACM" | tail -30
```

The first two run on the host, the last two inside the VM.
