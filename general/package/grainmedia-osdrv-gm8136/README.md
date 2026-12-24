# JRS_P08GM1SXN_MB0825 (GM8135S pan/tilt camera)

OpenIPC on a Chinese pan/tilt cloud camera (stock firmware: Gwell `npc`), keeping the vendor
U-Boot. **This branch is for this board only.** It changes the whole `gm8135_lite` image: for
example, `fw_printenv` answers with fixed values. Do not use it on another GM8135 or GM8136 camera.

Check that your board matches before anything: silkscreen `JRS_P08GM1SXN_MB0825`, SoC GM8135S,
8 MB SPI NOR, sensor SC1045, U-Boot prompt `Gwelltimes#`. All of this was done on one unit.

**Flashing can brick the camera.** Recovery with a CH341A programmer was never tested on this
board. You do this at your own risk.

## What works

| Feature | State |
|---|---|
| 720p video at 15 fps, JPEG snapshot, MJPEG, web UI | works |
| WiFi (MT7601U), Ethernet | works |
| Picture not mirrored, IR-cut | works |
| Pan/tilt, centering at boot | works |
| Microphone and speaker | work, as raw PCM on two local ports (see [Audio](#audio)) |
| Audio in RTSP, ONVIF or the web UI | does not work: majestic has no audio on this SoC |
| Automatic day/night | off: the light sensor reads an ordinary room as night |
| IR LEDs | switched by the board's own light sensor, not by software |
| Reset button (hold 5 s: erase settings, reboot) | installed; the erase itself is not tested |
| Network update with settings kept | works |

## Hardware

| Part | Chip |
|---|---|
| SoC | Grain Media GM8135S-QC (ARMv5TE), 64 MB RAM |
| Flash | 8 MB SPI NOR, MX25L64 family |
| WiFi | MediaTek MT7601UN on USB |
| Ethernet PHY | IC+ IP101GR |
| Sensor | SC1045, 1280x720, on the lens board |
| Pan/tilt | two steppers through a ULN2803, no limit switches |
| Other | 8002B audio amplifier, microphone, speaker, microSD, reset button |

| Function | GPIO |
|---|---|
| Sensor power-down | 16, must be low |
| Pan motor | 28, 29, 30, 31 |
| Tilt motor | 52, 53, 54, 57 |
| Reset button | 51, low while pressed |
| IR-cut | 60, held level: low = day, high = night |

GPIO number = bank * 32 + bit.

## Serial console

J5, next to the SoC, 115200 8N1, **3.3 V**:

| J5 pin | Signal |
|---|---|
| 1 (square pad) | camera TX |
| 2 | GND |
| 3 | camera RX |

Never connect VCC.

**The GND trick, needed at every reset.** The camera TX pin is also a boot strap, and with the
adapter connected the camera does not start. Unplug the adapter's GND, power-cycle or reboot,
and plug GND back at once.

## Build

For WiFi, create `general/package/grainmedia-osdrv-gm8136/files/wlan.conf` first. Skip it for a
camera on Ethernet only.

```
network={
  ssid="YOUR_SSID"
  psk="YOUR_PASSWORD"
}
```

**That file and the image built with it hold your WiFi password.** Do not commit or share them.
This keeps git from adding the file by accident:

```sh
echo general/package/grainmedia-osdrv-gm8136/files/wlan.conf >> .git/info/exclude
```

```sh
make BOARD=gm8135_lite
```

The output is in `output/images/`. After editing this package, rebuild it with:

```sh
make BOARD=gm8135_lite br-grainmedia-osdrv-gm8136-dirclean
make BOARD=gm8135_lite br-majestic-webui-dirclean
make BOARD=gm8135_lite
```

## First installation

Outline for someone who knows U-Boot and SPI flash. Read all of it first.

### Rules

- **Back up the whole flash first**, twice, and compare the checksums. On the stock firmware the
  whole chip is `/dev/mtdblock5`; the serial console is a root shell. The dump and the stock boot
  log hold passwords, so do not share them.
- **Never run `saveenv` while the stock firmware is in flash.** The environment is at 0x50000, in
  the middle of the stock kernel.
- **Never write below 0x50000.** The vendor loader and U-Boot are there, without a checksum: a
  damaged copy is executed as it is.
- Do not flash OpenIPC's `u-boot-gm8135-nor.bin`. Its DDR setup differs from this board's.
- First prove that your programmer reads this chip. It is the only recovery if the result does
  not boot.

### Flash layout

| Range | Content |
|---|---|
| 0x000000-0x030000 | vendor loader and U-Boot, unchanged |
| 0x030000-0x050000 | left over from the stock kernel |
| 0x050000-0x060000 | U-Boot environment |
| 0x060000-0x800000 | `firmware.bin` (kernel, squashfs), then `rootfs_data` (settings) |

### 1. Write the image

Extend `firmware.bin` with 0xFF to exactly 0x7A0000 (7995392) bytes, so that no stock data is
left to be mounted as settings:

```sh
fw=output/images/firmware.bin
{ cat $fw; head -c $((0x7A0000 - $(stat -c %s $fw))) /dev/zero | LC_ALL=C tr '\0' '\377'; } > flash-0x60000.img
```

Write it at 0x60000 from a Linux that does not run from the flash, with nothing on the flash
mounted. Here that was OpenIPC started from RAM and an SD card, with the image on the card at
32 MiB. Stop majestic first.

```sh
# camera; mtd5 must be "ALL", size 00800000, erase size 00010000
cat /proc/mtd
dd if=/dev/mmcblk0 of=/dev/mtdblock5 bs=65536 skip=512 seek=6 count=122 conv=notrunc,fsync
```

`seek=6` is what protects U-Boot. Before any reboot, compare the checksums of both ranges: the
first 0x50000 bytes with your dump, and 0x60000 to the end with the image. If one differs, do not
reboot or power off; write again.

A programmer can do the same: put the image into a copy of your dump at 0x60000 and write the
whole chip. Not tried on this board.

### 2. Set up U-Boot

Stop at `Gwelltimes#` (press Enter during start) and type:

```
setenv lm sf read 0x02000000 0x60000 0x1f0000
setenv cmd1 mem=64M gmmem=30M console=ttyS0,115200 user_debug=31 init=/init
printenv
```

The console can drop characters, so compare both lines. `bootcmd` must be
`sf probe 0:0;run lm;bootm 0x2000000`, and `bootargs` must not be set. Then `boot`. Only when the
camera comes up and `/overlay` is mounted as jffs2, reset, enter the two lines again and save them
with `saveenv`.

### 3. Set the root password

The image has an empty root password and SSH accepts it. Run `passwd` at once.

## Update a flashed camera

U-Boot and its environment are not written, and settings are kept. The camera is offline for about
90 s; do not cut the power.

```sh
# PC
scp -O output/images/openipc.gm8135-nor-lite-split.tgz root@CAMERA_IP:/tmp/fw.tgz
```

```sh
# camera
/etc/init.d/S95majestic stop
cd /tmp && sysupgrade -z --archive=/tmp/fw.tgz
```

`-z` is required: without it the script may replace itself with a downloaded version.

**Do not run `firstboot`, or `sysupgrade` without a local file.** They fetch the official image,
which lacks this board's fixes and its WiFi driver.

Files changed by hand on the camera stay in `/overlay` and hide the new ones from the image.

## Recovery

- **The kernel starts but finds no root:** at `Gwelltimes#`, set `lm` and `cmd1` as above and add
  `mtdparts=` and `root=` to `cmd1` with the sizes of your image. Do not save it.
- **Anything else:** write your dump back with a CH341A and a SOIC8 clip. The camera must be
  unpowered, the serial adapter disconnected and the data lines at 3.3 V. Not tested on this board.

## Audio

`files/src/jrsaudio.c` runs inside majestic and serves raw PCM: 8000 Hz, mono, signed 16 bit little
endian, one client at a time. The ports listen on the camera's 127.0.0.1 only, because they have no
login. Reach them over SSH.

| Port | Direction |
|---|---|
| 8001 | connect and read: microphone |
| 8002 | connect and write: speaker |

```sh
# camera: record 10 seconds, then play it
timeout 10 nc 127.0.0.1 8001 > /tmp/mic.raw
timeout 15 nc 127.0.0.1 8002 < /tmp/mic.raw
```

`nc` on the camera does not stop at the end of its input, so end it with `timeout`. On a PC, play a
recording with `aplay -t raw -f S16_LE -r 8000 -c 1 mic.raw`.

The speaker overloads the microphone when both run. `audio_drv` now and then logs
`scheduling while atomic` while audio runs; the camera kept running in the tests. It hung once,
with the gmlib debug levels under `/proc/videograph` raised, so leave those alone.

## What the changes do

| Problem | Fix | Where |
|---|---|---|
| No picture | GPIO 16 low | `load_grainmedia` |
| Tearing, purple left edge | 15 fps, sensor mirror off | `load_grainmedia` |
| Noise, jagged edges | sensor register 0x3640 = 0x02 | `S96sc1045` |
| Mirrored picture | flip in the capture unit, preloaded into majestic | `src/jrsflip.c` |
| Audio codec dead | `output_mode=1`, no "close audio" write | `load_grainmedia` |
| No audio in majestic | own PCM ports | `src/jrsaudio.c` |
| Tilt motor only buzzes | motor pin mux | `S94jrs` |
| Head position unknown after boot | drive to the end stops, then half the travel back | `S97center` |
| PTZ slow in the web UI | 8 times more steps per click | `.mk`, patches `ptz.cgi` |
| Reset button | erases `rootfs_data` | `S97reset` |
| Vendor U-Boot environment | fixed `fw_printenv`, `fw_setenv` that does nothing | `fw_printenv`, `.mk` |
| JPEG and MJPEG fail | `video0.size` set | `majestic.yaml` |
| No WiFi | MT7601U driver, patched for kernel 3.3 | defconfig, `all-patches/mt7601u-openipc` |

Do not reload `fisp_sc1045` on a running camera: capture stops. Do not load the stock WiFi module:
the kernel crashes.
