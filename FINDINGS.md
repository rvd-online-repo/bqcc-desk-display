# Stock firmware findings

Backup: `bqcc-firmware/backup-20261201-195659/dump1.bin`. 16 MiB, two identical
reads, sha256 `a262dba545b552992bd9e3e317588ce8f21846e1edfd73a28451089b64ee31d1`.
Extracted with `dump_tool extract` into `bqcc-firmware/firmware/`.

## Flash log

| Date | What | Result |
|---|---|---|
| 2026-12-01 | Full backup over FEL (`dump_flash.sh`) | 2 identical reads, sha256 `a262dba5…31d1` |
| 2026-12-01 | `carplay-only.bin` ROOTFS written (`flash_rootfs.sh`). Removed `auto.mod`, `eclink.mod`, `hicar.mod`, `motolink.mod`, `wireless.rar`. boot0/bootA/UDISK untouched | Written + read-back verified (ROOTFS sha256 `378af357…7119`). Boots normally. iPhone side of PhoneLink unresponsive, "Auto Connect: Mirror" locked, wired iPhone opens an empty "Apple mirror" page |
| 2026-12-01 | `flash_rootfs.sh --restore`: original ROOTFS back for an A/B test | Written + read-back verified. Same locked iPhone panel on the original. After a settings reset from the unit's menu, iPhone mode defaulted to **CarPlay**, and **CarPlay works**. The cause was the saved "Mirror" setting, not the removed modules |

| 2026-12-01 | `carplay-only.bin` ROOTFS flashed again, on top of the reset settings (CarPlay mode) | Written + read-back verified. **CarPlay works.** Current state of the unit |

**Notes from the A/B test:**
- The iPhone half of PhoneLink (Carplay / Mirror / Auto Connect) is unresponsive in stock firmware too: a stock quirk. Changing the iPhone mode takes a settings reset.
- The settings reset rewrites UDISK (settings); ROOTFS isn't touched. `flash_rootfs.sh` never writes UDISK, so the reset CarPlay setting survives a ROOTFS flash.

Restore: FEL SD card in the unit, then `./flash_rootfs.sh --restore`.

## System

- **OS: Melis RTOS** (Allwinner, RT-Thread based). OpenSBI + Melis kernel in `1_bootA/epos.img`.
- Firmware version: `HZ-BX-MIPI-F1026-FM-1.4SDK-20240712-0947`, OS `F133-20220107`.
- Build path in binaries: `melis-4.x-release-1.4/source/livedesk/beetles/CarApp/Build/F133_Melis/`.
- Boot: `startup.sh` only runs `insmod d:\apps\desktop.mod`. The desktop app loads the rest.

## Modules (`2_ROOTFS.bin.out/mod/`)

| Module | Size | Role (inferred) |
|---|---|---|
| `carplay.mod` | 871 KB | Wired CarPlay. Contains Apple AccessorySDK (`MFiSAP.c`, pair-setup) |
| `wireless.mod` (+ `wireless.rar`) | 2.2 MB | Wireless CarPlay + wireless Android Auto |
| `auto.mod` | 920 KB | Wired Android Auto |
| `hicar.mod` | 570 KB | Huawei HiCar |
| `eclink.mod` | 407 KB | EasyConnection (Android screen mirroring) |
| `motolink.mod` | 3 KB | Motorcycle link? (stub) |
| `oak.mod` | 854 KB | Likely the main media/UI framework |
| `cedar.mod`, `vcoder.mod`, `video_play.mod` | | Video decode/playback (Cedar VE) |
| `display.mod`, `mixture.mod`, `sensor_play.mod`, `charset.mod`, `slib.mod`, `ginkgo.mod`, `update.mod` | | Display, layer mixing, camera, fonts, libs, firmware update |
| `apps/desktop.mod`, `apps/init.axf` | | Launcher / main app |

## Display & touch (`sys_config.fex`)

- LCD driver `he0801a068`, **MIPI DSI** (`lcd_if = 4`), native **600×1600**
  (portrait panel, rotated), 150×94 mm, 60 MHz dclk.
- Touch: `ctp_twi_id = 3`, address **93 (0x5D) → Goodix GT9xx**, reports 1280×480 (scaled).

## CarPlay authentication

- CarPlay modules use Apple's AccessorySDK MFiSAP code. No MFi chip seen on the
  board yet, so how authentication actually happens (I²C chip vs software) is
  **unresolved**. Not needed for the "keep Melis" plan, because stock CarPlay is untouched.
- `UDISK/CarPlay/default.keychain`: 1071-byte Apple binary plist, likely
  paired-device records. **Back up, don't publish.**

## Network / privacy scan (static, 2026-12-01)

All URLs, domains and IPs in the kernel, every `.mod` and `init.axf` (full list
in `network-scan.txt`):

| Found | Where | What it is |
|---|---|---|
| `www.carbit.com.cn/down5/…`, `/down6/…` (11×) | `eclink.mod` | Download links for the EasyConnection Android companion app (shown as QR code) |
| `dl.mirroring.app.sageres.com/…` | `init.axf` | Download page for the "Mirroring Suite" phone app (QR code) |
| `www.baidu.com` | `eclink.mod` | Probably an internet reachability check in Android mirroring mode |
| `8.8.8.8` | `epos.img` | Probably lwIP's default DNS server |
| `192.168.43.x`, `192.168.21.1`, `192.168.66.125` | various | Local addresses: Android hotspot / phone-link networks |
| openssl.org, dns-sd.org, apple.com DTD, lwip, ntfs-3g | various | Library boilerplate strings |

No vendor backend, telemetry or update server found in `carplay.mod` /
`wireless.mod`. Caveats: a string scan misses obfuscated or runtime-built
addresses. More important: the unit has no internet uplink of its own. Its
Wi-Fi is an access point the phone joins for wireless CarPlay, and an iPhone in
CarPlay doesn't share internet with the head unit. The internet-related bits
all sit in the Android mirroring module (`eclink.mod`).

## User config (`3_UDISK.bin.out/Config.ini`)

- Plain-text settings: brightness/contrast/hue, `maxVolume=22`, `uiType=2`,
  `screenResolution=2`, `defaultSource=Radio`, camera/brake/illumination GPIOs…
- Factory-menu passwords stored in plain text: `factoryPaswword=113266`,
  `logoPassword=112233`. Try them in the settings screen for hidden options.
- `config_checksum.bin` sits next to it, so edits probably need the checksum
  updated (see d1s-melis-tools docs).
