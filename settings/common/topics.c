/* What each setting does, where it came from, and what this card makes of it. */
#include "topics.h"
const topic_t topics[TOPICS] = {
  { "Presets",
     "A preset fills in every picture setting at once. Standard is the game as it was drawn, in clean 32-bit colour. "
     "Authentic looks like a real Voodoo. Enhanced smooths edges and textures. Maximum also draws at twice the size.",
     "Late-1990s drivers often came with a slider from \"best performance\" to \"best quality\", because each extra "
     "cost frame rate.",
     "Change anything afterwards and the preset becomes Custom." },
  { "Antialiasing",
     "A pixel is either inside a triangle or outside it, so a slanting edge turns into steps. Multisampling tests "
     "four points in each pixel and mixes the colours by how many are covered. The T-Buffer draws the whole picture "
     "four times, slightly shifted, and blends them. FXAA looks for steps in the finished picture and smooths them "
     "over.",
     "3dfx used the T-Buffer way on the Voodoo 5 in 2000. NVIDIA's GeForce3 brought multisampling to PC games in "
     "February 2001. FXAA is much later: an NVIDIA engineer published it in 2009.",
     "FXAA is cheapest and a little soft. Multisampling should cost little, as the Pi draws in small tiles, and it "
     "smooths fences and leaves too. The T-Buffer is best, and four times the work." },
  { "Drawing resolution",
     "The Pi can draw the 3D finer than the game asks: 800 x 600, 1024 x 768, or twice as wide and high. The monitor "
     "is switched to match. The PC does no extra work. Text and menus are only enlarged.",
     "It is how the Voodoo 5 and GeForce2 smoothed the picture in 2000: they drew more than they showed, called "
     "supersampling. \"Double\" does the same on a monitor that cannot show it all.",
     "More work for the Pi: about half as much again, twice, and three times. All are fast enough alone. With 4x "
     "multisampling, 1024 x 768 may drop below 40 pictures a second. The T-Buffer ignores this setting." },
  { "Texture filtering",
     "A texture is a small picture stretched over a surface. Sharp pixels shows its nearest dot. Bilinear blends the "
     "nearest four. Trilinear also blends the copies kept for near and far, hiding the line where one takes over.",
     "Smooth textures at full speed were a big part of the first Voodoo's appeal in 1996. Some rivals, such as the "
     "Matrox Mystique, could not filter textures at all.",
     "All four are done by the Pi and cost little. Game's choice is what the game asked for in 1997." },
  { "Texture sharpness",
     "Distant surfaces use smaller copies of a texture, called mipmaps. This makes the card hold on to the larger "
     "copies for longer. You see more detail, but it sparkles as you move.",
     "Tweaking programs called it \"LOD bias\". In 2000, reviewers blamed the Voodoo 5's default setting for its "
     "slightly washed-out look.",
     "Goes well with a higher drawing resolution, which calms the sparkle." },
  { "Authentic Voodoo mode",
     "Copies what a Voodoo did to its colours: work in 24-bit, store in 16-bit with dithering, then smooth the dots "
     "on the way to the monitor. Every enhancement is turned off.",
     "The first Voodoo cards went on sale in 1996. Most people saw them through a CRT, which softened the picture a "
     "little more.",
     "You can still change colour depth, dithering and the output filter below it, to see what each one does." },
  { "Inside a Voodoo",
     "A Voodoo worked out each pixel in 24-bit colour, which has 16.7 million shades. It then cut the pixel down to "
     "16 bits, or 65,536 shades, to store it. Look at the sky in the picture: with too few shades, it splits into "
     "bands.",
     "It was about memory. A 4 MB Voodoo had 2 MB for the screen. Two 640 x 480 pictures and a depth buffer take 1.8 "
     "MB in 16-bit, and would not have fitted in 32-bit.",
     "We can do the same. The Pi draws in 32-bit and cuts down the finished picture. A real Voodoo did it for every "
     "layer, so its smoke and glass were a little rougher." },
  { "Dithering",
     "When a shade is missing, dithering mixes dots of the two nearest ones. From a distance the eye blends them. "
     "Press Zoom to see the pattern, a small square that repeats across the screen.",
     "Printers and early computers used the same trick. On a Voodoo it hid the bands well, at the price of a fine "
     "grain in dark scenes.",
     "Only needed in 16-bit colour." },
  { "The \"22-bit\" output filter",
     "As the picture left for the monitor, the card averaged pixels that were nearly the same, turning dither dots "
     "back into in-between shades. Voodoo 1 and 2 blended four pixels in a row. Voodoo 3 could blend a square of 2 x "
     "2.",
     "3dfx said the result was as good as 22-bit colour. Screenshots were taken before the filter, so in print the "
     "Voodoo 3 looked worse than it did on a desk. It caused many arguments.",
     "The Pi can do this last, just as the real cards did. Our version is a close imitation, not a copy." },
  { "NVIDIA and 32-bit colour",
     "A 32-bit card stores all 24 bits of colour, and uses the other 8 for transparency or nothing. No dots and no "
     "bands, but twice the data to move for every pixel.",
     "NVIDIA's RIVA TNT offered it in 1998, but slowly. The TNT2 of 1999 lost about 10 to 25% of its speed. 3dfx "
     "chose speed and kept the Voodoo 3 at 16-bit. It added 32-bit in 2000, with the Voodoo 4 and 5.",
     "This card always draws in 32-bit, so it costs nothing extra." },
  { "The T-Buffer",
     "It holds several copies of a picture, each drawn slightly differently, and blends them. Shift them by part of "
     "a pixel and edges turn smooth. Shift them in time for motion blur, or shift the camera for depth of field.",
     "3dfx announced it in the summer of 1999. The T is for Gary Tarolli, a 3dfx founder. The idea came from the "
     "accumulation buffer in expensive Silicon Graphics workstations.",
     "Choose the T-Buffer under Antialiasing and this card really does draw four copies of each frame. Motion blur "
     "and depth of field are imitations made from one finished picture. In return, they work in every game." },
  { "Motion blur",
     "Film is exposed for a moment, so moving things smear, and 24 frames a second look smooth. Games draw frozen "
     "instants. The T-Buffer blended several instants into one frame.",
     "3dfx showed it in Quake III at the Comdex show in November 1999. Each game had to be written for it, and "
     "hardly any were.",
     "We mix in the frames before this one. It leaves a trail rather than a true smear, but needs nothing from the "
     "game." },
  { "Depth of field",
     "A camera focuses at one distance, and nearer and farther things blur. The T-Buffer drew the scene from several "
     "points around the lens, all aimed at the same spot, and blended them.",
     "3dfx explained it with stills from animated films. Like motion blur, it needed help from the game. It became "
     "common years later, once cards could run small programs for each pixel.",
     "We blur by depth, and guess that you are looking at the middle of the screen. Scores and maps may blur too, so "
     "treat it as an experiment." },
  { "The Voodoo 5 5500",
     "Two VSA-100 chips shared the work, each drawing its own groups of lines, with 64 MB of memory. It was in "
     "3dfx's first family with 32-bit colour.",
     "Planned for 1999, it reached the shops in the middle of 2000 and met the GeForce2. Its antialiasing was "
     "admired, its speed less so. In December 2000 3dfx agreed to sell its technology to NVIDIA.",
     "The four-chip Voodoo 5 6000 was never sold. A few prototypes survive." },
  { "Look like another card",
     "Sets the colour, filtering and antialiasing to resemble a card of the time. Compare the sky and the crate as "
     "you go through the list.",
     "Voodoo 1 has soft textures and dithered colour. The Mystique has no filtering. The TNT2 has clean colour. The "
     "Voodoo 5 and GeForce3 have smooth edges, by two different methods.",
     "A likeness only. It copies the look, not the speed or the faults. The Mystique also drew glass as a mesh of "
     "dots, which we leave out." },
  { "Digital Vibrance",
     "Makes dull colours stronger while leaving greys alone. It is applied to the finished picture, so every game "
     "can use it.",
     "New on NVIDIA's GeForce2 MX in June 2000. It stayed in NVIDIA's drivers for decades, and players used it to "
     "make opponents stand out.",
     "Costs the Pi very little." },
  { "Bloom",
     "Bright parts of the picture are copied, blurred and added back, so lamps, explosions and windows glow into "
     "what is around them.",
     "Not a 3dfx feature. It appeared in a few games around 2000 and 2001, such as Ico on the PlayStation 2, and "
     "spread after the makers of Tron 2.0 published their method in 2004.",
     "We cannot tell a lamp from a white wall, so snow and skies may glow too. Low is the safest." },
  { "Picture style",
     "The Pi runs a small program for every pixel of the finished picture. Black and white, and the green and amber "
     "monitors, keep only the brightness. Cel shading cuts each colour down to a few flat bands and draws ink where "
     "the brightness or the distance jumps. VGA, EGA and CGA allow only 256, 16 or 4 colours, mixed with dots.",
     "Single-colour monitors were normal on PCs until the late 1980s: green, amber or white, whatever the program "
     "sent. IBM's colour cards were CGA (1981), EGA (1984) and VGA (1987). Cel shading made its name in 2000 with "
     "Jet Set Radio on the Dreamcast.",
     "Works in every game. Cel shading suits simple textures best. EGA and CGA make small text hard to read." },
  { "Brightness (gamma)",
     "Gamma brightens dark shades more than light ones, so corridors open up while white stays white. The curve "
     "shows what goes in along the bottom and what comes out up the side.",
     "A Voodoo drove the monitor by itself while a game ran, so the desktop's brightness settings had no effect. "
     "3dfx's control panel had its own gamma sliders.",
     "Replaces the brightness the game asks for." },
  { "On-screen statistics",
     "FPS is pictures a second. ISA is how much the PC sent over the bus, in a second and in a picture. Then come "
     "the triangles in a picture, and how busy and how warm the Pi is.",
     "Quake players typed \"timedemo\" to get one number at the end. Watching it live needed extra programs.",
     "If ISA is near 3 MB/s the bus is the limit, and only the game's own settings help. If the Pi is near 100%, "
     "turn an enhancement off." },
};
