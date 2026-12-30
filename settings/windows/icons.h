/* A small picture for each tab, in Windows 95's 16 colours. . is clear, the letters are in icon_colours. */
static const char icon_colours[] = "kwrRgGbByosdcCm"; static const unsigned char icon_rgb[][3] = { { 0, 0, 0 }, { 255, 255, 255 }, { 128, 0, 0 }, { 255, 0, 0 }, { 0, 128, 0 }, { 0, 255, 0 }, { 0, 0, 128 }, { 0, 0, 255 },
    { 255, 255, 0 }, { 128, 128, 0 }, { 192, 192, 192 }, { 128, 128, 128 }, { 0, 128, 128 }, { 0, 255, 255 }, { 128, 0, 128 } };
static const char *const icons[][16] = {
{ /* 3D quality: a cube */
"................", ".......kk.......", ".....kkCCkk.....", "...kkCCCCCCkk...", ".kkCCCCCCCCCCkk.", ".kkkCCCCCCCCkkk.", ".kcckkCCCCkkbbk.", ".kcccckkkkbbbbk.",
".kccccckkbbbbbk.", ".kccccckkbbbbbk.", ".kccccckkbbbbbk.", ".kccccckkbbbbbk.", "..kkccckkbbbkk..", "....kkckkbkk....", "......kkkk......", "................" },
{ /* colour: red, green and blue */
"................", ".....kkkkkk.....", "....kRRRRRRk....", "...kRRRRRRRRk...", "...kRRRRRRRRk...", "...kRRRRRRRRk...", "..kkkRRRRRRkkk..", ".kGGGkkkkkkBBBk.",
"kGGGGGGkkBBBBBBk", "kGGGGGGkkBBBBBBk", "kGGGGGGkkBBBBBBk", "kGGGGGGkkBBBBBBk", ".kGGGGk..kBBBBk.", "..kkkk....kkkk..", "................", "................" },
{ /* Voodoo 5 effects: a ball that leaves a trail */
"................", "................", ".........kkkk...", ".......kkRRRRk..", "ss.dd.kRRwwRRRk.", ".......kRRwRRRRk", "..ss.ddkRRRRRRRk", ".......kRRRRRRRk",
"ss.dd.dkRRRRRRRk", ".......kRRRRRRrk", "..ss.ddkRRRRRrrk", ".......kRRRRrrk.", ".ss.dd..krrrrk..", ".........kkkk...", "................", "................" },
{ /* other cards: a card with its slot contacts */
"................", "kk..............", "sk..............", "skkkkkkkkkkkkkkk", "skgggggggggggggk", "skgkkkkkggkkkggk", "skgkdddkggkdkggk", "skgkdddkggkkkggk",
"skgkdddkggggGggk", "skgkkkkkggkkkggk", "skgggggggggggggk", "skkkkkkkkkkkkkkk", "sk.yoyoyoyoyo...", "sk.yoyoyoyoyo...", "sk..............", "kk.............." },
{ /* brightness: the sun */
".......oo.......", ".......yo.......", "..o....yo....o..", "..yo........oy..", "...y..oooo..y...", ".....oyyyyo.....", "....oyywyyyo....", "ooy.oywyyyyo.yoo",
"yyo.oyyyyyyo.oyy", "....oyyyyyyo....", ".....oyyyyo.....", "...y..oooo..y...", "..yo........oy..", "..o....yo....o..", ".......yo.......", ".......oo......." },
{ /* statistics: bars */
"................", ".k..............", ".k..........kkk.", ".k..........kRk.", ".k..........kRk.", ".k......kkk.kRk.", ".k......kyk.kRk.", ".k......kyk.kRk.",
".k..kkk.kyk.kRk.", ".k..kGk.kyk.kRk.", ".k..kGk.kyk.kRk.", ".k..kGk.kyk.kRk.", ".k..kGk.kyk.kRk.", ".kkkkkkkkkkkkkkk", "................", "................" },
{ /* card options: three sliders */
"................", "..kk............", ".kswk...........", "kksskkkkkkkkkkk.", ".ksdk...........", "..kk............", ".........kk.....", "........kswk....",
"kkkkkkkkksskkkk.", "........ksdk....", ".........kk.....", ".....kk.........", "....kswk........", "kkkkksskkkkkkkk.", "....ksdk........", ".....kk........." },
{ /* overclocking: a speed dial */
"................", ".....kkkkkk.....", "...kkwwwwwwkk...", "..kwwwwdwwwRRk..", ".kwwdwwwwwwRRRk.", ".kwwwwwwwwkwRRk.", "kwwwwwwwwkkwwRRk", "kwdwwwwwkkwwwRRk",
"kwwwwwwkkwwwwwwk", "kwwwwwkkkkwwwdwk", "kwwwwwkkkkwwwwwk", ".kwwwwwkkwwwwwk.", ".kkkkkkkkkkkkkk.", "................", "................", "................" },
{ /* game profiles: a joystick */
"................", "......kkk.......", ".....kRRRk......", ".....kRwRk......", ".....kRRRk......", "......kkk.......", "......kdk.......", "......kdk.......",
"......kdk.......", "......kdk..kk...", "..kkkkkdkkkRRk..", ".ksssssssssssdk.", ".kswwwwwwwwwsdk.", ".ksssssssssssdk.", ".kdddddddddddkk.", "..kkkkkkkkkkkk.." },
{ /* about: a question */
"................", "....kkkkkkk.....", "...kwwwwwwwk....", "..kwwwBBBwwwk...", ".kwwwBBwBBwwwk..", ".kwwwBBwBBwwwk..", ".kwwwwwwBBwwwk..", ".kwwwwwBBwwwwk..",
".kwwwwBBwwwwwk..", ".kwwwwwwwwwwwk..", "..kwwwBBwwwwk...", "...kwwBBwwwk....", "....kkkwwwk.....", "......kwwk......", ".......kwk......", "........kk......" } };
