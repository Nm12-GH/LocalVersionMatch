# LocalVersionMatch for Switch 1 · Build 6

English · [日本語](SWITCH-JA.md)

Use a Switch 1 running homebrew to send an official Switch 1 game update to a nearby console. The receiver uses **Match Version with Local Users**. A PC is needed to generate a new index. You do not need to install the update on the sender.

Build 4 completed one transfer from a Switch 1 in applet mode to a Switch 2. Check installation on the receiver separately. Only share updates you are authorized to distribute. Base games, DLC, split NSPs, NSZ files and simultaneous transfers to multiple receivers are unsupported.

## 1. Get the sender

Download **LocalVersionMatch-Build6.zip** from [Releases](https://github.com/Nm12-GH/LocalVersionMatch/releases/tag/build-6). Extract it and copy the `switch` folder to the root of the sender SD card. Skip compilation when using this ZIP.

### Optional source build

Download and extract this fork's source ZIP or clone the repository. The source ZIP does not include a compiled NRO. In a devkitPro shell with the Switch development tools and libnx installed, open the directory containing `prepare.py` and run

```sh
make -C native
```

The output is `native/LocalVersionMatch.nro`. Build it once for this version.

## 2. Choose how to supply delivery information

Build 6 reads the NSP directory on the sender. The group screen shows which source it used.

- **Matching .lvm4** uses the index beside your NSP.
- **Reused .lvm4** uses an existing index under another name in the same folder if the metadata and content set match.
- **Installed patch (NS)** tries the console's delivery service when the exact same update is installed and no matching index is available. This path is experimental and untested on hardware. To try it, skip PC preparation and copy only the NSP to `updates`. It does not install anything on the sender.

### PC preparation for updates without a matching index or installed patch

Use Python 3.12 or later. You need your own `prod.keys`, Switch 1 firmware ZIP or extracted firmware directory, and an update NSP. Keep these files private. The offline tool does not require Linux, the Python LDN package or a special Wi-Fi adapter.

From the repository root, run the following commands with your own paths. On Windows, you can use `py` in place of `python`.

```sh
python -m pip install pycryptodome
python prepare.py "D:/updates/game.nsp" --keys "D:/private/prod.keys" --firmware "D:/private/firmware.zip"
```

This creates or replaces `game.nsp.lvm4` beside `game.nsp`. Keep the full NSP filename, including its extension, before `.lvm4`. Regenerate the index whenever the NSP changes. Build 6 cannot read older `.lvm` files. Generate your own index. Build 6 skips the full-file hash and cannot detect all corruption.

## 3. Copy files to the sender's SD card

```text
sdmc:/
├── switch/LocalVersionMatch/LocalVersionMatch.nro
└── updates/
    ├── game.nsp
    └── game.nsp.lvm4  (omit only when testing the installed patch path)
```

Keep the keys and firmware on your PC. Use short filenames and a single, unsplit NSP. FAT32 cannot store a single file of 4 GiB or larger. The sender lists up to 256 NSPs.

## 4. Transfer and verify

1. **Receiver** — Highlight the game on the HOME Menu. Press **+** and select **Software Update → Match Version with Local Users → Next → Create Group**.
2. **Sender** — Open the Homebrew Menu through **Album** in applet mode. Launch LocalVersionMatch, select the NSP with Up/Down and press **A**. Build 6 reads the archive directory and verifies the metadata NCA before scanning for groups.
3. **Sender** — Select the matching group and press **A** to join. Press **Y** to rescan, **B** to go back or cancel, or **+** to exit.
4. **Receiver** — Once **Updater** appears, select **Start Session**. Keep both consoles awake. The sender shows progress for each content file, so the percentage may restart.
5. **Receiver** — Wait for installation to finish, check the game version and launch the game. **Session complete** on the sender confirms the transfer only.

## Troubleshooting

- **No group listed** — Check that the receiver created a group for the same game and press **Y** on the sender.
- **ldnConnect 0x0000C2CB** — Try launching through Album in applet mode. The host application can affect access to local communication.
- **Transfer stopped** — Check the latest session in `sdmc:/updates/LocalVersionMatch.log`. Record the failing function, error code, system versions and launch mode. Redact private data before sharing any excerpt.

The PC index uses the original Python sender's game-update profile (23.0.1) and the LDN system service. The sender stops if the service is unavailable.

## Optional Windows loopback test

With MinGW GCC on PATH, run these commands from the repository root. The test uses synthetic data on `127.0.0.1` ports 55555 and 55556. It does not exercise console wireless communication.

```powershell
python -m venv .venv
.venv/Scripts/python -m pip install pycryptodome
gcc -O2 -o .venv/host.exe native/tests/host.c -lws2_32
.venv/Scripts/python test_sender.py
```

Based on [Belopode/LocalVersionMatch](https://github.com/Belopode/LocalVersionMatch/tree/ad97cea938f037687ed392e4273d893eb1b2e969). See [LICENSE](LICENSE).
