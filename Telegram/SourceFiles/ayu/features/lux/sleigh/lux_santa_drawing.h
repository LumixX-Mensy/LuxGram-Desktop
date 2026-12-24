/*
LuxGram: how Santa, his sleigh and a deer look. The same file as lux_santa.txt in the version for Android.
Licensed under GNU GPL v. 2 or later.
*/
#pragma once

namespace Lux {

constexpr char kSantaDrawing[] = R"lux(# Santa, his sleigh and a deer of LuxGram. A line is: fill | stroke | width | path. A fill is a colour, "x0 y0 x1 y1 colour colour ..." for a
# straight gradient, or "r x y radius colour" for a glow. A path: M L C Q Z as in SVG, E x y rx ry turn is an ellipse, R x y w h r a rounded
# rectangle. "coat", "deep" and "horn" are the colours of a deer. A number with f moves with the wind in the hat, with g a little.
= deer
#f3e6d3|-|0|E -22.5 -7 4.6 2.8 -0.7
0 -12 0 11 coat coat deep|-|0|M -21 -3 C -21 -13 -8 -10 0 -9.5 C 8 -9 14 -12 19 -19 L 27 -14 C 24 -4 23 5 16 8.5 C 8 10 0 6 -8 8.5 C -17 11 -21 5 -21 -3 Z
#f3e6d3|-|0|M 26 -15 C 27 -7 25 0 19 4 C 20 -3 20 -8 21 -12 Z
-|horn|1.7|M 23 -28 C 19 -34 16 -39 20 -47 M 19.6 -34 Q 25 -36 27 -41 M 18.6 -39 Q 13 -40 12 -46
-|horn|2|M 26 -28 C 22 -34 19 -39 26 -47 M 22.6 -34 Q 28 -36 30 -41 M 21.6 -39 Q 16 -40 15 -46
deep|-|0|E 19.5 -27 4.6 2.1 -0.35
20 -31 34 -15 coat coat deep|-|0|M 19 -23 C 19 -31 28 -31 32 -26 L 38 -22 C 41 -18 37 -15 33 -15.5 C 28 -14 22 -13 19 -16 Z
#1d1410|-|0|E 28.6 -23.6 1.35 1.35 0
#ffffff|-|0|E 29 -24.1 0.45 0.45 0
-|#c8232c|2.6|M 16 -15.5 Q 21 -8 25.5 -9 M 0 -9.5 Q 2.5 0 0 7.5
#ffcf4d|#a8731a|0.6|E 22 -7 2.4 2.4 0
= red
r 39 -20 11 #bfff463c|-|0|E 39 -20 11 11 0
#ff3b30|-|0|E 38.6 -20 3 3 0
= dark
#2b1c14|-|0|E 38.6 -20 2 2 0
= santa
#3fae57|-|0|R -31 -27 11 11 1.5
-|#ffe08a|1.6|M -25.5 -27 L -25.5 -16 M -31 -21.5 L -20 -21.5
-34 -20 -12 0 #b9824a #8a5a2c|-|0|M -33 4 C -38 -14 -26 -21 -20 -20 C -11 -21 -6 -10 -10 5 Z
-14 -30 14 4 #f0424b #d3202c #a01020|-|0|M -13 6 C -17 -14 -10 -28 1 -28 C 12 -27 17 -12 14 6 Z
#ffffff|-|0|R 4.5 -24 4.4 28 2
#231a1a|-|0|R -14 -8 29 4.4 0
#ffcf4d|#a8731a|0.7|R 3.6 -9.2 6.2 6.8 1.2
#f7c9a4|-|0|E 4 -34.5 7.6 7.8 0
#ffffff|#d6dfeb|0.6|M -4 -36 C -8 -26 -4 -18 5 -16g C 13 -18 15 -27 11.6 -33 C 8 -29 0 -29 -4 -36 Z
#ffffff|#d6dfeb|0.4|E 4.6 -30.6 3.8 1.9 0.25
#ffffff|#d6dfeb|0.4|E 9.6 -30.8 3.4 1.8 -0.25
#f0a184|-|0|E 8.4 -33.2 2 2 0
#2a1c18|-|0|E 6.2 -36.4 1.05 1.05 0
#2a1c18|-|0|E 10 -36.4 0.95 0.95 0
-14 -52 10 -38 #b01522 #ee3f49|-|0|M -4.6 -39 C -4 -50 6 -52 9 -46 L 12 -39.5 Z
-14 -52 10 -38 #b01522 #ee3f49|-|0|M -3 -44 C -3 -53 -13 -52f -19 -44f C -12 -47f -6 -42 -4.6 -39 L 3 -47 Z
#ffffff|#d6dfeb|0.6|E -19.5 -43f 3.5 3.5 0
#ffffff|#d6dfeb|0.5|R -6.6 -42.4 20 5 2.5
-|#c81c28|7|M 5 -21 Q 12 -13 20 -16
-|#ffffff|7.6|M 19 -16.2 L 20.4 -16.4
#2f7d46|-|0|E 24.4 -17 3.9 3.9 0
-|#8a5a12|3.9|M -34 23 L 24 23 C 40 23 45 11 37 7 M -20 23 L -17 13 M 14 23 L 13 13
-|#ffcf4d|2.3|M -34 22.4 L 24 22.4 C 40 22.4 45 11 37 7 M -20 23 L -17 13 M 14 23 L 13 13
0 -14 0 16 #f2474c #cf1d2a #8c0d1b|#ffcf4d|1.5|M -38 -13 C -39 4 -31 15 -17 15 L 16 15 C 29 15 32 5 33 -3 C 34 -9 38 -11 41 -10 C 37 -17 27 -15 25 -5 C 22 2 6 0 -6 -2 C -20 -4 -25 -14 -38 -13 Z
-|#ffd977|1.4|M -25 1 C -16 10 -4 4 -9 6.5 M -4 8 C 4 2 12 11 20 3
)lux";

} // namespace Lux
