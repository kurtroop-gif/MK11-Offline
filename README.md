[English](README.md) | [Русский](README.ru.md)

# MK11 Offline · 1.1.3

Source code for an unofficial GoldHEN plugin that enables offline play in Mortal Kombat 11 on PS4 (CUSA11379). It targets game version 1.30 with the modified 1.31 package. This repository supports code review, local builds and contributions. It excludes the game, modified patch, DLC, saves and signing keys.

**For players** — [How the plugin works, what it saves, how to disable OTA updates and how to remove the PRX](TRANSPARENCY.md) (in Russian). Version 1.1.3 restores Towers of Time reward cards, preserves level 3 gear XP and lets you remove augments for 1,000 Koins. If a slot looks out of date, reopen the character screen. [Release notes](CHANGELOG.md)

Older clients may display T10103 when installing 1.1.3. Restart the game after installation.

## Verify an existing file

You can check the SHA-256 digest without loading the plugin or connecting to a PS4. Cross-check the digest against a trusted source. Verifying the OTA package signature also requires the Python package cryptography.

```sh
python3 build-support/verify.py /path/to/mk11-offline.prx
python3 build-support/verify.py /path/to/mk11-offline.prx --ota /path/to/mk11.ota
```

SHA-256 of the 1.1.3 release PRX

```text
eea75c67886db851d7a0f16c76bb2adddd81b0a8df91f0948b93c9492e234f61
```

## Source map

| Files | What to review |
|---|---|
| [plugin_main.c](native/plugin_main.c) and [worker.c](native/worker.c) | Startup, hooks, worker threads and shutdown |
| [login.c](native/login.c) and [ws.c](native/ws.c) | Local HTTP and WebSocket handling, routes and timers |
| [profile.c](native/profile.c), [transactions.c](native/transactions.c) | SQLite storage, inventory, Krypt transactions and the Forge |
| [client43.h](native/client43.h), [install.h](native/ota/install.h), [public.h](native/ota/public.h) | HTTPS, package verification, public key and file replacement |
| [server](server) | Python reference implementation and source of build-time tables. The PRX runs without a separate Python server |
| [ota-server](ota-server) | Go update server. Requires a trusted local proxy that overwrites X-OTA-IP. Host configuration and secrets are excluded |

The native directory contains the final source files produced by the internal 1.1.3 generators. Numbers in filenames indicate when each component was introduced. Only headers used in the release build remain in native/diagnostics. The release excludes D55 and D56 network diagnostics.

## Build on Linux x86-64

Tested with Clang and LLD 18, GNU binutils, Bash, patch and Python 3.12. The [build.sh](build.sh) script runs locally. A fresh git clone requires the additional inputs listed below.

1. Set OO_PS4_TOOLCHAIN to the absolute path of the [OpenOrbis PS4 Toolchain](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain) root containing link.x, include, lib and bin/linux/create-fself. In the tested environment, the SHA-256 digests were `e52b4bf39ecf6db66c861d130fe89a67aec6e34c5af394faf60331a1655769c1` for link.x and `6232098c3eed1b801c97ae90f271315b898c11c5c630831abce7331b502f952c` for create-fself.
2. Place the [GoldHEN Plugins SDK](https://github.com/GoldHEN/GoldHEN_Plugins_SDK) source at revision `bcea3c7ef01dac6d7f9f49ebf9e90fe66d86f5f7` in vendor/GoldHEN_Plugins_SDK. The build applies the [Detour patch](build-support/Detour.patch) to a copy in the build directory.
3. Extract the CPython 3.11.11 source into work/standalone/Python-3.11.11 and the SQLite 3.47.2 amalgamation into work/standalone/sqlite-amalgamation-3470200.
4. Prepare three local data files from your own copy of the game. The build requires no console logs, credentials, profile or previous plugin version.

| Path | Format |
|---|---|
| logs/ps4_items.txt | TSV with columns guid, name, character, slot |
| logs/sequences/sequences.txt | TSV with the sequence GUID, first definition GUID and name |
| runtime/PortalDefinitions.mko | Tower definitions for CUSA11379 1.30 |

See [inputs.sha256](build-support/inputs.sha256) for the expected checksums. This repository does not yet include tools to extract the two TSV files from the game. Reproducing 1.1.3 byte for byte requires matching inputs. Keep game files and personal dumps out of issues.

```sh
export OO_PS4_TOOLCHAIN=/absolute/path/to/PS4Toolchain
export PS4_LD=ld.lld-18
export PS4_CC=clang-18
export MK11_TEST_PRX=/path/to/previous/mk11-offline.prx
bash build.sh
```

The build prints the PRX path and checks its SHA-256 digest. Other tool versions may produce different bytes. The script neither installs the plugin on the console nor signs an OTA package. Review all components and make backups before running the plugin.

## Developer checks

Before building, set `MK11_TEST_PRX` to a previous release downloaded from GitHub. Building and signing require Python with cryptography, a C compiler and Go 1.24+. Signing repeats the checks on the candidate. Any failed check stops the operation.

For each OTA release, copy the `### EN` and `### RU` bullet lists from [CHANGELOG.md](CHANGELOG.md) into a notes file and replace the fixes. Run `python3 build-support/changelog.py 1.1.4 notes.md /path/to/mk11-offline.prx >release.md` with the actual version and verified PRX. Review the UTC date and checksum, commit the changelog and use the exact contents of release.md for GitHub Release.

Run these commands from the repository root. The recipe and WebSocket checks use synthetic data. The OTA check uses a disposable test key and a temporary directory.

```sh
python3 -m unittest discover -s tests
python3 native/ota/test.py /path/to/mk11-offline.prx
(cd ota-server && GO111MODULE=off go test .)
```

The OTA server requires Go with os.OpenRoot (1.24+). The plugin verifies signatures using the key in public.h. The stock 1.1.3 build rejects third-party packages signed with a different key.

The [MIT License](LICENSE) covers the project’s own code. See [third-party notices](THIRD_PARTY_NOTICES.md) and [bug reporting guidelines](SECURITY.md). This project is independent of the game’s rights holders.
