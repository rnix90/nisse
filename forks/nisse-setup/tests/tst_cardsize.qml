// SPDX-FileCopyrightText: 2026 nisse
// SPDX-License-Identifier: GPL-2.0-or-later

// N-901i: the size of the wizard's page card (src/qml/cardsize.js), run by qmltestrunner (tests/e2e/test_nisse_setup_card.sh).
// Upstream made the card 40% of the screen wide and 70% high: 410 x 420 px on the mini PC's 1024 x 600 panel, too small for any page.
import QtQuick
import QtTest

import "../src/qml/cardsize.js" as CardSize

TestCase {
    name: "CardSize"

    readonly property int gu: 18   // Kirigami's grid unit at the default font

    function test_the_1024_by_600_panel_gets_a_card_big_enough_for_a_page() {
        const w = CardSize.cardWidth(1024, gu);
        const h = CardSize.cardHeight(600, gu);
        verify(w >= 36 * gu, "wide enough for text to wrap with room: " + w);
        verify(h >= 30 * gu, "high enough for a page and the buttons: " + h);
    }

    function test_the_card_always_keeps_a_margin_from_the_screens_edges() {
        const sizes = [[640, 480], [800, 600], [1024, 600], [1024, 768], [1280, 720], [1366, 768], [1920, 1080], [3840, 2160]];
        for (const [sw, sh] of sizes) {
            verify(CardSize.cardWidth(sw, gu) <= sw - 2 * gu, "width at " + sw + ": " + CardSize.cardWidth(sw, gu));
            verify(CardSize.cardHeight(sh, gu) <= sh - 2 * gu, "height at " + sh + ": " + CardSize.cardHeight(sh, gu));
        }
    }

    function test_a_big_screen_keeps_the_upstream_proportions() {
        compare(CardSize.cardWidth(1920, gu), 768, "40% of 1920");
        compare(CardSize.cardHeight(1080, gu), 756, "70% of 1080");
        compare(CardSize.cardWidth(3840, gu), 1536);
    }

    function test_a_tiny_screen_gets_the_whole_screen_less_the_margins_not_a_card_that_does_not_fit() {
        compare(CardSize.cardWidth(640, gu), 640 - 2 * gu);
        compare(CardSize.cardHeight(480, gu), 480 - 2 * gu);
    }
}
