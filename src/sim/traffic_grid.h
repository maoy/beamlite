// A region's signalised street grid, as the traffic AI sees it (see sim/traffic.c).
#pragma once

// Junction columns at xs (avenues along z, half-width xh) and rows at zs (streets along x, half-width zh).
// Junctions can be switched off (`off` bit per node), links can be blocked (`blk`: pairs of node
// indices), and a grid can go without signals (`noSignals`: always green, nothing drawn).
typedef struct { int nx, nz; float xs[5], zs[5], xh[5], zh[5]; unsigned off; int nblk; int blk[2][2]; int noSignals; } TrafficGrid;
