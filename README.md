# LocalVersionMatch

## Switch 1 homebrew sender (Build 6)

[English setup and build guide](SWITCH-EN.md) · [日本語の導入手順・ビルド方法](SWITCH-JA.md)

[Download Build 6](https://github.com/Nm12-GH/LocalVersionMatch/releases/tag/build-6) · [Build 4](https://github.com/Nm12-GH/LocalVersionMatch/releases/tag/build-4)

Build 6 reads the NSP directory on Switch 1 and reuses matching `.lvm4` files. If the exact update is already installed, the sender can also try the console's delivery service. This experimental path still needs hardware testing. For an uninstalled update with no matching index, run `prepare.py` on a PC first. Only share updates you are authorized to distribute. Keep keys, firmware, packages and indexes private.

## Original Linux version

Send or dump an official Switch 1 game update `.nsp` over an unmodified Nintendo Switch / Switch 2 wirelessly using **Match Version with Local Users**

## Requirements

- **Linux** with **Python 3.12+** (required by [`ldn`](https://github.com/kinnay/LDN))
- **Wi-Fi adapter** supporting passive monitor scan + STA mode
- **Files in `switch/`**:
  - `switch/prod.keys` (for LDN encryption & NSP/firmware decryption)
  - A Switch 1 **firmware `.zip` or extracted firmware folder** inside `switch/` (used to automatically read the `ns` delivery HMAC keys)
- **A valid update `.nsp`** (when sending)

## Setup

Install Python dependencies:

```bash
python3 -m venv .venv
.venv/bin/pip install -r requirements.txt
```

Stop NetworkManager (and `wpa_supplicant` on Ubuntu) before running, and restart them afterwards:

```bash
sudo systemctl stop NetworkManager wpa_supplicant
```

If you use a firewall (e.g. `ufw`), make sure incoming TCP `55556` is allowed on the `ldn` interface so the console's update transfer isn't blocked (`firewalld` is handled automatically).

## Usage

### Send an update

1. On your Switch / Switch 2: highlight the game → press **`+`** → **Software Update** → **Match Version with Local Users** → **Next** → **Create Group**.
2. On Linux:
   ```bash
   sudo -E .venv/bin/python main.py /path/to/update.nsp --phy phy0
   ```
3. Once `Updater` appears in the console's group, select **Start Session**.

### Dump an installed update

1. On your Switch / Switch 2: highlight the updated game → press **`+`** → **Software Update** → **Match Version with Local Users** → **Next** → **Create Group**.
2. On Linux:
   ```bash
   sudo -E .venv/bin/python main.py --dump --phy phy0
   ```
3. Once `Dumper` appears in the console's group, select **Start Session**. (It saves the `.nsp` in the current folder.)

Common options:

```bash
# Scan 5 GHz channels as well, custom lobby nickname
sudo -E .venv/bin/python main.py update.nsp --phy phy0 --channels 1,6,11,36,40,44,48 --nickname "UpdateHost"

# Dump to a specific file with verbose logging
sudo -E .venv/bin/python main.py --dump -o dumped.nsp --phy phy0 -v

# Custom prod.keys / firmware path and verbose logging
sudo -E .venv/bin/python main.py update.nsp --keys ~/prod.keys --firmware ~/Firmware.zip -v
```

## Credits

- [kinnay/LDN](https://github.com/kinnay/LDN)
- [Switchbrew](https://switchbrew.org/)
