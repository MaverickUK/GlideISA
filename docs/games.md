# Games

Our driver replaces the file `GLIDE2X.OVL` (DOS) that a game loads. Games with Glide built in talk straight to a Voodoo's registers and cannot work.
**None of these has been tried with the card yet.** The split comes from
[James Mackenzie's list](https://www.jamesfmackenzie.com/reference/dos-glide-games/),
[VOGONS](https://www.vogons.org/viewtopic.php?t=886) and [Glidulator's compatibility list](https://github.com/ElTentakel/Glidulator).

| Should be possible | Notes |
|---|---|
| Grand Theft Auto | Uses the simple `guTex` texture manager and direct drawing |
| Tomb Raider | Only the later "Voodoo Rush" patch. Needs `BOARD=rush` in `GLIDEISA.CFG` |
| Descent II | The D2_3DFX patch, not D2VOODOO |
| Carmageddon Splat Pack, Screamer 2, Extreme Assault, Blood, Archimedean Dynasty | |
| Redguard | Heavy for ISA |

| Cannot work | |
|---|---|
| Glide built in | Tomb Raider's first 3dfx patch, EF2000, Whiplash / Fatal Racing, Battle Arena Toshinden, Actua Soccer 96, VR Soccer 96, Starfighter 3000 |

Quake and Quake II use OpenGL on top of Glide and need the Windows driver, which does not exist yet. They would also be slow: see the custom-Quake idea in [status.md](status.md).
