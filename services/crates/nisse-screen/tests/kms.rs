// SPDX-License-Identifier: GPL-2.0-or-later
//! Review N-812d (S15): the graphics-card fallback reads the picture from where the card says it starts (offsets[0]), not from the
//! start of the buffer.

use nisse_screen::kms::rgb_from_xrgb;

#[test]
fn the_picture_is_read_from_its_offset_row_by_row() {
    // 2x2 pixels, rows of 12 bytes (4 of padding), starting 16 bytes in; each pixel is B, G, R, X
    let mut bytes = vec![0xEE_u8; 16];
    bytes.extend_from_slice(&[1, 2, 3, 0, 4, 5, 6, 0, 9, 9, 9, 9]);
    bytes.extend_from_slice(&[7, 8, 9, 0, 10, 11, 12, 0, 9, 9, 9, 9]);
    let rgb = rgb_from_xrgb(&bytes, 16, 12, 2, 2).unwrap();
    assert_eq!(rgb, [3, 2, 1, 6, 5, 4, 9, 8, 7, 12, 11, 10]);
    // a buffer too short for what the card claims is refused, not read past
    assert_eq!(rgb_from_xrgb(&bytes, 24, 12, 2, 2), None);
    assert_eq!(rgb_from_xrgb(&bytes, 16, 4, 2, 2), None);
}
