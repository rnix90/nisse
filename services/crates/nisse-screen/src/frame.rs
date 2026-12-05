// SPDX-License-Identifier: GPL-2.0-or-later
//! Pictures of the screen: how much two differ, whether one is just black, PNG both ways, and waiting for the screen to
//! stop changing.

/// A picture as 8-bit RGB rows.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Frame {
    pub w: u32,
    pub h: u32,
    pub rgb: Vec<u8>,
}

/// A channel differs by more than noise.
const NOISE: u8 = 8;
/// Fewer lit pixels than this share is a blanked display.
const BLANK_SHARE: f64 = 0.001;

/// The share of pixels that differ; 1.0 when the sizes do.
pub fn changed_fraction(a: &Frame, b: &Frame) -> f64 {
    if a.w != b.w || a.h != b.h || a.rgb.len() != b.rgb.len() {
        return 1.0;
    }
    let total = a.rgb.len() / 3;
    if total == 0 {
        return 0.0;
    }
    let changed = a
        .rgb
        .as_chunks::<3>()
        .0
        .iter()
        .zip(b.rgb.as_chunks::<3>().0.iter())
        .filter(|(pa, pb)| pa.iter().zip(*pb).any(|(x, y)| x.abs_diff(*y) > NOISE))
        .count();
    changed as f64 / total as f64
}

pub fn is_blank(frame: &Frame) -> bool {
    let total = frame.rgb.len() / 3;
    let lit = frame
        .rgb
        .as_chunks::<3>()
        .0
        .iter()
        .filter(|p| p.iter().any(|c| *c > NOISE))
        .count();
    total == 0 || (lit as f64 / total as f64) < BLANK_SHARE
}

pub fn png_encode(frame: &Frame) -> Result<Vec<u8>, String> {
    let mut out = Vec::new();
    {
        let mut encoder = png::Encoder::new(&mut out, frame.w, frame.h);
        encoder.set_color(png::ColorType::Rgb);
        encoder.set_depth(png::BitDepth::Eight);
        let mut writer = encoder.write_header().map_err(|e| e.to_string())?;
        writer.write_image_data(&frame.rgb).map_err(|e| e.to_string())?;
    }
    Ok(out)
}

/// The picture scaled down so that neither edge is longer than `edge`, each new pixel the average of the ones it covers.
/// A picture that already fits comes back as it is.
pub fn shrink(frame: &Frame, edge: u32) -> Frame {
    let long = frame.w.max(frame.h);
    if long <= edge || edge == 0 {
        return frame.clone();
    }
    let scaled = |v: u32| ((u64::from(v) * u64::from(edge) + u64::from(long) / 2) / u64::from(long)).max(1) as u32;
    let (w, h) = (scaled(frame.w), scaled(frame.h));
    // The old pixels the new pixel `i` of `new` covers: at least one.
    let span = |i: u32, new: u32, old: u32| {
        let from = u64::from(i) * u64::from(old) / u64::from(new);
        let to = (u64::from(i) + 1) * u64::from(old) / u64::from(new);
        from as usize..(to as usize).max(from as usize + 1)
    };
    let mut rgb = Vec::with_capacity(w as usize * h as usize * 3);
    for y in 0..h {
        for x in 0..w {
            let (mut sum, mut count) = ([0u64; 3], 0u64);
            for row in span(y, h, frame.h) {
                for column in span(x, w, frame.w) {
                    let at = (row * frame.w as usize + column) * 3;
                    for (total, value) in sum.iter_mut().zip(&frame.rgb[at..at + 3]) {
                        *total += u64::from(*value);
                    }
                    count += 1;
                }
            }
            rgb.extend(sum.map(|total| (total / count) as u8));
        }
    }
    Frame { w, h, rgb }
}

/// The largest picture accepted: twice an 8K screen.
const MAX_PIXELS: u64 = 7680 * 4320 * 2;

/// Reads an 8-bit RGB or RGBA PNG.
pub fn crop(frame: &Frame, part: crate::proto::Rect) -> Frame {
    let within = |at: i32, len: i32, size: u32| {
        let len = i64::from(len).clamp(1, i64::from(size));
        let at = i64::from(at).clamp(0, i64::from(size) - len);
        (at as usize, len as usize)
    };
    let (x, w) = within(part.x, part.w, frame.w);
    let (y, h) = within(part.y, part.h, frame.h);
    let row = frame.w as usize * 3;
    let rgb = (y..y + h)
        .flat_map(|line| &frame.rgb[line * row + x * 3..line * row + (x + w) * 3])
        .copied()
        .collect();
    Frame {
        w: w as u32,
        h: h as u32,
        rgb,
    }
}

pub fn png_decode(bytes: &[u8]) -> Result<Frame, String> {
    let mut decoder = png::Decoder::new(std::io::Cursor::new(bytes));
    decoder.set_transformations(png::Transformations::normalize_to_color8());
    let mut reader = decoder.read_info().map_err(|e| e.to_string())?;
    let (w, h) = (reader.info().width, reader.info().height);
    if u64::from(w) * u64::from(h) > MAX_PIXELS {
        return Err("the picture is too large".into());
    }
    let mut data = vec![0; reader.output_buffer_size()];
    let info = reader.next_frame(&mut data).map_err(|e| e.to_string())?;
    data.truncate(info.buffer_size());
    let rgb = match info.color_type {
        png::ColorType::Rgb => data,
        png::ColorType::Rgba => data
            .as_chunks::<4>()
            .0
            .iter()
            .flat_map(|p| [p[0], p[1], p[2]])
            .collect(),
        other => return Err(format!("unexpected picture type {other:?}")),
    };
    Ok(Frame { w, h, rgb })
}

#[derive(Debug, Clone)]
pub struct SettleCfg {
    pub poll_ms: u64,
    pub stable_polls: u32,
    pub max_polls: u32,
    /// A change below this share counts as still.
    pub floor: f64,
}

impl Default for SettleCfg {
    fn default() -> Self {
        SettleCfg {
            poll_ms: 100,
            stable_polls: 3,
            max_polls: 50,
            floor: 0.01,
        }
    }
}

#[derive(Debug)]
pub struct SettleOutcome {
    pub settled: bool,
    pub frame: Frame,
    /// The share of pixels that changed between the last two pictures.
    pub last_change: f64,
}

/// Takes pictures until the screen is quiet. One or two failed captures are tolerated; three in a row are an error, never
/// a made-up picture.
pub fn settle_loop(
    next: &mut dyn FnMut() -> Result<Frame, String>,
    sleep: &mut dyn FnMut(u64),
    cfg: &SettleCfg,
) -> Result<SettleOutcome, String> {
    const MAX_FAILURES: u32 = 3;
    let mut previous: Option<Frame> = None;
    let (mut stable, mut failures, mut last_change) = (0, 0, 0.0);
    for poll in 0..cfg.max_polls {
        if poll > 0 {
            sleep(cfg.poll_ms);
        }
        match next() {
            Ok(current) => {
                failures = 0;
                if let Some(before) = &previous {
                    last_change = changed_fraction(before, &current);
                    stable = if last_change < cfg.floor { stable + 1 } else { 0 };
                }
                if stable >= cfg.stable_polls {
                    return Ok(SettleOutcome {
                        settled: true,
                        frame: current,
                        last_change,
                    });
                }
                previous = Some(current);
            }
            Err(error) => {
                failures += 1;
                stable = 0;
                if failures >= MAX_FAILURES {
                    return Err(format!("the screen could not be captured: {error}"));
                }
            }
        }
    }
    match previous {
        Some(frame) => Ok(SettleOutcome {
            settled: false,
            frame,
            last_change,
        }),
        None => Err("the screen could not be captured".into()),
    }
}
