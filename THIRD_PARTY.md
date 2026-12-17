# Third-party components

BlindCraft's own code is MIT-licensed (see LICENSE). It uses:

| Component | Licence | How it is used |
|---|---|---|
| [BWAPI 4.4.0](https://github.com/bwapi/bwapi) | LGPL-3.0 | The client libraries (BWAPILIB, BWAPIClient) are compiled from source and linked into BlindCraft.exe. `BWAPI.dll`, which runs inside StarCraft, is the unmodified official release; the Windows package includes it when the build can fetch it. `data/bwapi.ini` is based on BWAPI's default settings file. Because BlindCraft's complete source and build files are public, you can rebuild it against a modified BWAPI, as the LGPL requires. |
| [StormLib 9.40](https://github.com/ladislav-zezula/StormLib) | MIT | Reads the CDs' INSTALL.EXE archives for the install assistant. |
| [miniaudio 0.11.26](https://github.com/mackron/miniaudio) | Public domain or MIT-0 | Sound output for the earcons. |
| NVDA controller client (`nvdaControllerClient.dll`) | LGPL-2.1 | Optional. Loaded at runtime if present; the Windows package includes it. |
| Tolk (`Tolk.dll`) | LGPL-3.0 | Optional. Loaded at runtime if you add it. Not shipped. |
| ZDSR API (`ZDSRAPI.dll`), Boy control client (`BoyCtrl.dll`) | Proprietary, from their vendors | Optional. Loaded at runtime if present. Not shipped; get them from the screen reader's vendor. |

StarCraft and Brood War are © Blizzard Entertainment. BlindCraft contains no
game files. You need your own StarCraft and Brood War CDs. The install
assistant copies files from them and runs Blizzard's own 1.16.1 patch,
downloaded on request from the Internet Archive's copy of Blizzard's old
FTP server.

BlindCraft continues the idea of the abandoned "Starcraft Access" beta
(星际争霸无障碍辅助程序), whose author published no source code or
licence. BlindCraft is a clean rewrite: it copies the old mod's behaviour,
described in docs/ANALYSIS.md, but none of its code or text.
