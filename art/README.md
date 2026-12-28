# Artwork, used and unused

Rev A has **Slice** on the front and **Frame rate test** on the back, plus "Nostalgia by Peter Bridger" in small print.
Every other idea is kept here in full, in case a later board wants it.
`ideas/` has the vectors (`ideas/white/` for one-colour printing), `previews/` shows each one on the board.

## Fronts
White is silkscreen, gold is bare ENIG copper. ![All five](fronts.png)

| Name | Idea | Files |
|---|---|---|
| **Slice** (chosen) | A slice of pie with a triangle-mesh lattice: Pi and polygons | [vector](ideas/slice.svg), [on the board](previews/card-slice.png) |
| Raster Pi | A pi sign turning from triangles into pixels | [vector](ideas/raster-pi.svg), [on the board](previews/card-raster-pi.png) |
| Glider | A paper aeroplane with speed lines | [vector](ideas/glider.svg), [on the board](previews/card-glider.png) |
| Block G | A chunky extruded G, with edge-connector fingers underneath | [vector](ideas/block-g.svg), [on the board](previews/card-block-g.png) |
| Scanline | The name cut into scan lines | [vector](ideas/scanline.svg), [on the board](previews/card-scanline.png) |

## Backs
![All five](backs.png)

| Name | Joke | Files |
|---|---|---|
| **Frame rate test** (chosen) | 999 fps, if you face a wall | [vector](ideas/back-bench.svg), [on the board](previews/cardback-bench.png) |
| First Person Solderer | "You got the flux!" | [vector](ideas/back-solderer.svg), [on the board](previews/cardback-solderer.png) |
| Scenic view | Draw distance: 3 m, thanks to the fog | [vector](ideas/back-fog.svg), [on the board](previews/cardback-fog.png) |
| Missing texture | `board_back.pcx` | [vector](ideas/back-missing.svg), [on the board](previews/cardback-missing.png) |
| Caution | Low polygon area. Round objects may have corners | [vector](ideas/back-caution.svg), [on the board](previews/cardback-caution.png) |

`scripts/` drew them (`logos.py`, `backs.py`) and placed them on the board (`addlogo.py`, `art.py`). They were one-off tools and may need their paths adjusting.
Two things to keep when changing the art: no silkscreen finer than 0.18 mm, and the gold parts need ENIG.
