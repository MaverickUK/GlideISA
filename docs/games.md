# Games

Our driver replaces the file `GLIDE2X.OVL` (DOS) that a game loads. Games with Glide built in talk straight to a Voodoo's registers and cannot work.
**None of these has been tried with a real card yet.** GTA's demo and our Quake build work in DOSBox with the virtual card. The split comes from
[James Mackenzie's list](https://www.jamesfmackenzie.com/reference/dos-glide-games/),
[VOGONS](https://www.vogons.org/viewtopic.php?t=886) and [Glidulator's compatibility list](https://github.com/ElTentakel/Glidulator).

| Should be possible | Notes |
|---|---|
| Grand Theft Auto | **The demo runs in DOSBox** ([details](status.md)). Uses the simple `guTex` texture manager and direct drawing |
| Tomb Raider | Only the later "Voodoo Rush" patch. Needs `BOARD=rush` in `GLIDEISA.CFG` |
| Descent II | The D2_3DFX patch, not D2VOODOO |
| Carmageddon Splat Pack, Screamer 2, Extreme Assault, Blood, Archimedean Dynasty | |
| Redguard | Heavy for ISA |

## Free demos to test with
Playable demos their publishers gave away, from the [DOS Games Archive](https://www.dosgamesarchive.com/related-games/3dfx).
Copy our `GLIDE2X.OVL` over the one in the demo's folder. Program names are from Glidulator's test scripts.

| Demo | Start | Why it is a good test |
|---|---|---|
| Grand Theft Auto, `gta3dfx.zip` | `DEMOFX.EXE` in `GTA3DFX\GTADOS` | First choice: 2D scenery, `guTex` textures, direct drawing |
| Archimedean Dynasty | `AD3DFX.EXE` in `ADDEMO` | A full 3D game |
| Burnout: Championship Drag Racing, `burndemo.zip` | `BURNOUT.EXE` in `BURNDEMO` | Fog, lines. Its motion blur reads the screen back, which we cannot do |
| Extreme Assault | | Shooter with a separate Glide file |

| Cannot work | |
|---|---|
| Glide built in | Tomb Raider's first 3dfx patch, EF2000, Whiplash / Fatal Racing, Battle Arena Toshinden, Actua Soccer 96, VR Soccer 96, Starfighter 3000 |

**Quake:** the normal GLQuake needs Windows, for which we have no driver. [Our own DOS build](../games/quake/README.md) runs in DOSBox. Quake II still needs the Windows driver.
