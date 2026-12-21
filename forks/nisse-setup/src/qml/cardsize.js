// SPDX-FileCopyrightText: 2026 nisse
// SPDX-License-Identifier: GPL-2.0-or-later

// N-901i: the size of the wizard's page card. Upstream made it 40% of the screen wide and 70% high, which is 410 x 420 px on the mini PC's
// 1024 x 600 panel: no room for a page and its buttons. The card keeps those proportions on a big screen and never gets smaller than
// 36 x 30 grid units, nor bigger than the screen less a margin of one grid unit on every side.
.pragma library

function cardWidth(screenWidth, gridUnit) {
    return Math.round(Math.min(Math.max(screenWidth * 0.4, 36 * gridUnit), screenWidth - 2 * gridUnit));
}

function cardHeight(screenHeight, gridUnit) {
    return Math.round(Math.min(Math.max(screenHeight * 0.7, 30 * gridUnit), screenHeight - 2 * gridUnit));
}
